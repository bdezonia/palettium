/* Palettium ET4000AX DOS smoke test of BIOS modes 2Eh/2Fh and opt-in 30h.
 * DOS-only BIOS and port access stay outside the portable backend.
 * ONLY for a recoverable ET4000AX VM configured for 256/512/1024 KiB.
 * User MUST supply the VM's actual capacity; a wrong larger value is unsafe.
 */
#include <stdio.h>
#include <stdarg.h>
#include <conio.h>
#include <dos.h>
#include <string.h>
#include <stdlib.h>
#include "et4k.h"

static ET4K_State card;
static RG_Hardware hardware;
static RG_Device device;
static RG_HwBinding binding;
static RG_Mode mode;
static int probe800;
static FILE *report_file;
static unsigned requested_mode, actual_mode;
static unsigned seq4, gc5, gc6, crtc13, crtc14, crtc17;
static rg_offset failed_offset;
static unsigned failed_expected, failed_actual;

/* All console diagnostics are issued before switching or after restore.
 * Mirror them to a fresh, DOS-friendly text file. */
static void report(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    va_start(args, format);
    vfprintf(report_file, format, args);
    va_end(args);
}

/* Ignore all non-Q keys and consume extended-key scan codes as a pair.
 * In particular, an extended key with scan code 0x51 must not exit. */
static void wait_for_quit(void)
{
    int key;
    for (;;) {
        key = getch();
        if (key == 0 || key == 0xe0) {
            (void)getch();
            continue;
        }
        if (key == 'q' || key == 'Q') return;
    }
}

static unsigned dos_current_mode(void)
{
    union REGS r;
    r.h.ah = 0x0f;
    int86(0x10, &r, &r);
    return r.h.al;
}

/* Preserve the index port; never write register data. */
static unsigned dos_indexed_read(unsigned port, unsigned index)
{
    unsigned old, value;
    old = inp(port);
    outp(port, index);
    value = inp(port + 1u);
    outp(port, old);
    return value;
}

/* Explicit authorization to TRY 30h, not firmware discovery. */
static int dos_query_mode(void *ctx, unsigned bios)
{
    (void)ctx;
    return bios == ET4K_BIOS_640X400X8 ||
           bios == ET4K_BIOS_640X480X8 ||
           (probe800 && bios == ET4K_BIOS_800X600X8);
}

static rg_u8 dos_in(void *ctx, unsigned port)
{
    (void)ctx;
    return (rg_u8)inp(port);
}
static void dos_out(void *ctx, unsigned port, rg_u8 value)
{
    (void)ctx;
    outp(port, value);
}
static rg_u8 dos_mem_read(void *ctx, unsigned offset)
{
    rg_u8 __far *p;
    (void)ctx;
    p = (rg_u8 __far *)MK_FP(0xA000, offset);
    return *p;
}
static void dos_mem_write(void *ctx, unsigned offset, rg_u8 value)
{
    rg_u8 __far *p;
    (void)ctx;
    p = (rg_u8 __far *)MK_FP(0xA000, offset);
    *p = value;
}
static int dos_mode(void *ctx, unsigned width, unsigned height)
{
    union REGS r;
    ET4K_ModeInfo info;
    unsigned crtc;
    (void)ctx;
    if (!et4k_mode_info(width, height, RG_FMT_INDEX8, &info)) return 0;
    if (info.bios_mode == ET4K_BIOS_800X600X8 && !probe800) return 0;
    requested_mode = info.bios_mode;
    r.h.ah = 0;
    r.h.al = (unsigned char)requested_mode;
    int86(0x10, &r, &r);
    /* Preserve the original smoke-test path. For the new experiment,
     * require BIOS readback before the backend touches the aperture. */
    if (!probe800) return 1;
    actual_mode = dos_current_mode();
    if (actual_mode != requested_mode) return 0;
    crtc = (inp(0x3ccu) & 1u) ? 0x3d4u : 0x3b4u;
    seq4 = dos_indexed_read(0x3c4u, 4u);
    gc5 = dos_indexed_read(0x3ceu, 5u);
    gc6 = dos_indexed_read(0x3ceu, 6u);
    crtc13 = dos_indexed_read(crtc, 0x13u);
    crtc14 = dos_indexed_read(crtc, 0x14u);
    crtc17 = dos_indexed_read(crtc, 0x17u);
    /* Chain-4, 256-color shift, A000 64K aperture. Fail closed on
     * incompatible organization rather than assuming packed bytes. */
    return (seq4 & 8u) && (gc5 & 0x40u) && (gc6 & 0x0cu) == 4u;
}
static void dos_restore(void *ctx)
{
    union REGS r;
    (void)ctx;
    r.h.ah = 0;
    r.h.al = 3;
    int86(0x10, &r, &r);
}
/* This is strictly a ROM *identification hint* for the six known
 * C000h ET4000 option ROMs analyzed at v0036, not a chipset probe.
 * It reads bytes but never writes option-ROM space.
 */
static void dos_rom_identity(void)
{
    const unsigned char __far *rom=(const unsigned char __far *)MK_FP(0xC000,0);
    char date[9];
    char version[7];
    unsigned n;
    if (rom[0]!=0x55u || rom[1]!=0xaau || rom[2]!=0x40u ||
        rom[0x98u]!='V' || (rom[0x99u]!='1' && rom[0x99u]!='8') ||
        rom[0x9au]!='.') {
        report("C000h: no recognized ET4000 32KiB ROM signature.\n");
        return;
    }
    for (n=0;n<8u;++n) date[n]=(char)rom[0x8fu+n];
    date[8]='\0';
    for (n=0;n<6u;++n) version[n]=(char)rom[0x98u+n];
    version[6]='\0';
    if (date[2]!='/' || date[5]!='/') {
        report("C000h: ET4000-like ROM signature, date format unknown.\n");
        return;
    }
    report("C000h ROM identification hint: %s, BIOS date %s\n",
           version, date);
}

static void dos_crtc37_report(const ET4K_Port *io)
{
    ET4K_Crtc37 info;
    if (!et4k_crtc37_snapshot(io,&info)) {
        report("CRTC 37h: unavailable (missing I/O callback).\n");
        return;
    }
    report("CRTC 37h raw=%02Xh (index port %03Xh, previous index %02Xh)\n",
           (unsigned)info.raw_value,info.crtc_index_port,
           (unsigned)info.previous_index);
    report("   Width=%u-bit, chip depth=%uK; organization HINT=%lu KiB\n",
           info.bus_width_bits,info.chip_depth_k,
           info.capacity_hint/1024UL);
    report("   NOT verified VRAM! BIOS protection/board wiring may differ.\n");
    report("   Never use this hint to override the explicit 86Box VRAM setting.\n");
}

/* Exercise every visible byte, including distinct bank signatures.
 * Read all bytes only AFTER all writes, so bank aliases cannot pass. */
static rg_u8 probe_pattern(rg_offset p)
{
    return (rg_u8)((p ^ (p >> 8) ^ ((p >> 16) * 29UL)) & 255UL);
}

static int dos_probe800_memory(void)
{
    rg_offset p;
    for (p = 0; p < 480000UL; ++p)
        rg_write_byte(&device, p, probe_pattern(p));
    for (p = 0; p < 480000UL; ++p) {
        unsigned got = rg_read_byte(&device, p);
        unsigned expected = probe_pattern(p);
        if (got != expected) {
            failed_offset = p;
            failed_expected = expected;
            failed_actual = got;
            return 0;
        }
    }
    return 1;
}

static void dos_probe800_report(void)
{
    report("BIOS request=%02X actual=%02X restored=%02X\n",
           requested_mode, actual_mode, dos_current_mode());
    report("SEQ04=%02X GC05=%02X GC06=%02X CRTC13=%02X 14=%02X 17=%02X\n",
           seq4, gc5, gc6, crtc13, crtc14, crtc17);
}

static int run_test(int argc, char **argv)
{
    ET4K_Port io;
    unsigned y, x;
    unsigned long installed;
    int ok = 1;
    probe800 = argc == 3 && strcmp(argv[2], "800") == 0;
    if ((!probe800 && argc != 2) || (strcmp(argv[1],"INFO") != 0 &&
                      strcmp(argv[1],"256") != 0 &&
                      strcmp(argv[1],"512") != 0 &&
                      strcmp(argv[1],"1024") != 0) ||
        (probe800 && strcmp(argv[1],"512") != 0 &&
                     strcmp(argv[1],"1024") != 0)) {
        report("Usage: ET4KTEST INFO | 256 | 512 | 1024\n");
        report("Experimental: ET4KTEST 512 800 | 1024 800 (mode 30h)\n");
        report("INFO: DOS-only read-only ROM/register report, no mode switch.\n");
        report("Graphics: enter VRAM KiB explicitly, matching your 86Box setting.\n");
        report("A falsely larger VRAM value can corrupt graphics memory.\n");
        return 2;
    }
    memset(&io, 0, sizeof io);
    memset(&binding, 0, sizeof binding);
    io.in_port = dos_in;
    io.out_port = dos_out;
    dos_rom_identity();
    dos_crtc37_report(&io);
    if (strcmp(argv[1],"INFO") == 0) {
        report("INFO finished: no BIOS mode call, VRAM access or bank change.\n");
        return 0;
    }
    if (probe800 && dos_current_mode() != 3u) {
        report("Mode 30h test requires plain DOS BIOS text mode 03h.\n");
        return 2;
    }
    installed=(unsigned long)atoi(argv[1])*1024UL;
    io.mem_read = dos_mem_read;
    io.mem_write = dos_mem_write;
    io.set_mode = dos_mode;
    io.query_mode = dos_query_mode;
    io.restore = dos_restore;
    et4k_setup(&card, io, installed);
    et4k_make_hardware(&card, &hardware);
    if (probe800) {
        mode.width = 800u; mode.height = 600u;
        mode.format = RG_FMT_INDEX8; mode.stride = 0; mode.capacity = 0;
    } else if (!et4k_preferred_mode(&card, &mode)) {
        report("No compatible packed 8-bit ET4000AX mode for this VRAM size.\n");
        return 1;
    }
    report("Trying %ux%ux256 (Tseng BIOS %02Xh) on %s KiB VRAM.\n",
           mode.width,mode.height,
           probe800 ? ET4K_BIOS_800X600X8 :
           (mode.height == 480 ? ET4K_BIOS_640X480X8 : ET4K_BIOS_640X400X8),
           argv[1]);
    report("Graphics remain visible until Q is pressed (upper or lower case).\n");
    /* Persist preflight before changing mode; refuse if logging failed. */
    fflush(stdout);
    if (fflush(report_file) != 0 || ferror(report_file)) {
        puts("Cannot write ET4KTEST.TXT; mode not attempted.");
        return 1;
    }
    if (!rg_hw_open(&binding, &device, &hardware, &mode)) {
        report("ET4000AX setup failed. Check selected 86Box adapter.\n");
        if (probe800) dos_probe800_report();
        return 1;
    }
    if (probe800 && !dos_probe800_memory()) {
        rg_hw_close(&binding);
        dos_probe800_report();
        report("FAIL: mode 30h readback offset=%lu expected=%02X actual=%02X\n",
               (unsigned long)failed_offset, failed_expected, failed_actual);
        return 1;
    }
    /* Gradient covers only the active framebuffer and its legal banks. */
    for (y = 0; y < mode.height; ++y)
        for (x = 0; x < mode.width; ++x)
            rg_write_byte(&device, (rg_offset)y * mode.stride + x,
                          (rg_u8)(((x >> 2) + (y >> 2)) & 255U));
    for (x = 0; x < 256; ++x)
        rg_hw_palette(&binding, x, (rg_u8)x, (rg_u8)(255U-x), (rg_u8)x);
    /* Check non-border cells to make read and write banks diverge. */
    for (y = 0; y < mode.height; y += 29) {
        rg_offset p = (rg_offset)y * mode.stride + 13UL;
        rg_u8 want = (rg_u8)(((13U >> 2) + (y >> 2)) & 255U);
        if (rg_read_byte(&device, p) != want) ok = 0;
    }
    rg_software_line(&device, 0, 0, (int)mode.width-1,
                     (int)mode.height-1, 255);
    rg_software_line(&device, 0, (int)mode.height-1,
                     (int)mode.width-1, 0, 255);
    if (probe800) {
        rg_software_line(&device, 0, 0, 799, 0, 255);
        rg_software_line(&device, 0, 599, 799, 599, 255);
        rg_software_line(&device, 0, 0, 0, 599, 255);
        rg_software_line(&device, 799, 0, 799, 599, 255);
        rg_software_line(&device, 400, 0, 400, 599, 255);
        rg_software_line(&device, 0, 300, 799, 300, 255);
    }
    /* A user-visible image constitutes the primary mode verification. */
    /* No console output while graphics are visible. Flush a file-only
     * checkpoint so the test can be identified even before Q. */
    fprintf(report_file, "Graphics displayed; gradient sample readback: %s.\n",
            ok ? "PASS" : "FAIL");
    if (probe800)
        fprintf(report_file, "Full visible framebuffer readback: PASS (480000 bytes).\n");
    fprintf(report_file, "Waiting for Q; visual correctness requires user inspection.\n");
    fflush(report_file);
    wait_for_quit();
    rg_hw_close(&binding);
    report("Q received; BIOS mode after restore=%02X.\n", dos_current_mode());
    if (probe800) {
        dos_probe800_report();
        report("Expected pitch=%lu, visible bytes=480000, banks=0..7\n",
               (unsigned long)mode.stride);
        report("PASS: all 480000 visible bytes read back before drawing.\n");
        if (dos_current_mode() != 3u) {
            report("FAIL: BIOS did not return to text mode 03h.\n");
            return 1;
        }
    }
    if (!ok) {
        report("FAIL: ET4000AX VRAM readback\n");
        return 1;
    }
    report("PASS: ET4000AX VRAM readback. Did graphics appear correct?\n");
    return 0;
}

int main(int argc, char **argv)
{
    int result;
    int i;
    int log_failed;
    /* Overwrite rather than append: one file corresponds to one run. */
    report_file = fopen("ET4KTEST.TXT", "w");
    if (!report_file) {
        puts("Cannot create ET4KTEST.TXT in current directory; test not started.");
        return 1;
    }
    report("PALETTIUM ET4KTEST BUILD v0135\n");
    report("Arguments:");
    for (i = 1; i < argc; ++i) report(" %s", argv[i]);
    report("\n");
    result = run_test(argc, argv);
    report("Result exit code=%d\n", result);
    /* Check all previous writes, flush and close even if an error occurred. */
    log_failed = fflush(report_file) != 0 || ferror(report_file);
    if (fclose(report_file) != 0) log_failed = 1;
    if (log_failed) {
        puts("ERROR: ET4KTEST.TXT may be incomplete (write or close failed).");
        return 1;
    }
    puts("Diagnostic file: ET4KTEST.TXT (current directory).");
    return result;
}
