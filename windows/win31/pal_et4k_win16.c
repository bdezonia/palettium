/* Native Windows 3.1 platform adapter for the existing ET4000AX backend.
 * IMPORTANT: unlike real-mode DOS, MK_FP(0xA000, offset) is invalid here.
 * KERNEL's exported __A000H symbol is a protected-mode selector. Windows
 * 3.1 Guide to Programming: global selectors for memory-mapped hardware.
 * Do not call this adapter from Enable until the VDD and GDI lifecycle
 * are implemented. In particular, raw BIOS INT 10h is NOT sufficient to
 * coordinate DOS-session switching in 386 Enhanced mode.
 */
#include <windows.h>
#include <dos.h>
#include <conio.h>
#include "pal_et4k_win16.h"
#include "pal_boottrace.h"
#include "pal_trial_gate.h"
#include "vga_planar_hw.h"

static rg_u8 win16_in(void *ctx, unsigned port)
{
    (void)ctx;
    return (rg_u8)inp(port);
}
static void win16_out(void *ctx, unsigned port, rg_u8 value)
{
    (void)ctx;
    outp(port,value);
}
static rg_u8 win16_read(void *ctx, unsigned offset)
{
    const volatile rg_u8 FAR *p;
    PAL_Win16Video *w=(PAL_Win16Video *)ctx;
    p=(const volatile rg_u8 FAR *)MK_FP(w->aperture_selector,offset);
    return *p;
}
static void win16_write(void *ctx, unsigned offset, rg_u8 value)
{
    volatile rg_u8 FAR *p;
    PAL_Win16Video *w=(PAL_Win16Video *)ctx;
    p=(volatile rg_u8 FAR *)MK_FP(w->aperture_selector,offset);
    *p=value;
}
/* The chipset backend has selected and bounded the aperture span. */
static void win16_read_block(void *ctx,unsigned offset,rg_u8 *out,unsigned n)
{
    PAL_Win16Video *w=(PAL_Win16Video *)ctx;
    const volatile rg_u8 FAR *p=(const volatile rg_u8 FAR *)MK_FP(w->aperture_selector,offset);
    unsigned i;
    for (i=0;i<n;++i) out[i]=p[i];
}
static void win16_write_block(void *ctx,unsigned offset,const rg_u8 *in,unsigned n)
{
    PAL_Win16Video *w=(PAL_Win16Video *)ctx;
    volatile rg_u8 FAR *p=(volatile rg_u8 FAR *)MK_FP(w->aperture_selector,offset);
    unsigned i;
    for (i=0;i<n;++i) p[i]=in[i];
}
/* Caller has selected the write bank and bounded the span to this aperture.
 * Use indexed volatile stores: never advance a far pointer past FFFFh. */
#ifndef PAL_WIN31_S3
static void win16_fill(void *ctx, unsigned offset, unsigned count, rg_u8 value)
{
    volatile rg_u8 FAR *p;
    unsigned i;
    PAL_Win16Video *w=(PAL_Win16Video *)ctx;
    if (!count || (unsigned long)offset+count>65536UL) return;
    p=(volatile rg_u8 FAR *)MK_FP(w->aperture_selector,offset);
    for (i=0;i<count;++i) p[i]=value;
}
#endif
/* Win3.1 loads its display driver before USER.EXE is initialized.  The
 * Open Watcom `int86` runtime pulls in a fallback error handler that imports
 * USER ordinal 1 (MessageBox).  That creates a recursive early USER load:
 * BOOTLOG.TXT reports USER.DLL failure 02 and then PALTRIAL.DRV failure 02.
 *
 * Use a narrowly scoped, register-preserving INT 10h wrapper instead of
 * linking the entire dynamic `int86` runtime dispatcher.  The old int86
 * implementation ultimately executed INT 10h as well.  This does NOT
 * certify BIOS/VDD correctness; the trial remains Standard/256-or-512KiB gated.
 * Keep the OS-specific assembly here, not in the shared ET4000AX backend.
 *
 * The host branch is solely to permit alternate compilers to syntax-check
 * this platform bridge.  Only the Watcom path is linked in the Win16 DRV.
 */
#if defined(__WATCOMC__) && !defined(__386__)
static unsigned pal_win16_bios_int10(unsigned ax);
#pragma aux pal_win16_bios_int10 = \
    "push ds" \
    "push es" \
    "int 10h" \
    "pop es" \
    "pop ds" \
    parm [ax] value [ax] modify [bx cx dx si di];
#else
static unsigned pal_win16_bios_int10(unsigned ax)
{
    union REGS input,output;
    input.x.ax=ax;
    int86(0x10,&input,&output);
    return (unsigned)output.x.ax;
}
#endif

/* Native early-driver query: no int86 runtime or USER import. The VDD
 * selector is only a nonzero-address check, not identity verification. */
#if defined(PAL_WIN31_ENH_STARTUP) || defined(PAL_WIN31_S3)
#if defined(__WATCOMC__) && !defined(__386__)
static unsigned pal_win16_vdd_selector_native(void);
#pragma aux pal_win16_vdd_selector_native = \
    "push ds" \
    "push es" \
    "push bp" \
    "xor ax,ax" \
    "mov es,ax" \
    "xor di,di" \
    "mov ax,1684h" \
    "mov bx,000ah" \
    "int 2fh" \
    "mov ax,es" \
    "pop bp" \
    "pop es" \
    "pop ds" \
    value [ax] modify [bx cx dx si di];
unsigned pal_win16_vdd_selector(void) { return pal_win16_vdd_selector_native(); }
#else
unsigned pal_win16_vdd_selector(void) { return 0; }
#endif
#endif

static unsigned win16_bios_current_mode(void)
{
    return pal_win16_bios_int10(0x0f00u) & 255u;
}
static void win16_bios_set(unsigned mode)
{
    (void)pal_win16_bios_int10(mode & 255u);
}
#ifndef PAL_WIN31_S3
static int win16_query_mode(void *ctx,unsigned bios)
{
    PAL_Win16Video *w=(PAL_Win16Video *)ctx;
    return bios==ET4K_BIOS_640X400X8 || bios==ET4K_BIOS_640X480X8 ||
           (w && w->allow_800 && bios==ET4K_BIOS_800X600X8);
}
#endif
static int win16_set_checked_mode(PAL_Win16Video *w,unsigned wanted)
{
    unsigned actual;
    if (!w || !w->aperture_selector) return 0;
    /* Save the previous BIOS video mode BEFORE any attempt. Neither RAM
     * size nor ROM support is inferred from a returned BIOS mode number. */
    if (!w->previous_valid) {
        pal_boottrace("BIOS SAVE ENTER");
        w->saved_bios_mode=win16_bios_current_mode();
        pal_boottrace_hex("BIOS SAVED",w->saved_bios_mode);
        if (w->saved_bios_mode > 0x7Fu) return 0;
        w->previous_valid=1;
    }
    w->bios_mode_attempted=1;
    pal_boottrace_hex("BIOS REQUEST",wanted);
    win16_bios_set(wanted);
    pal_boottrace("BIOS SET RETURN");
    /* INT 10h AH=00h has no standardized success return. If AH=0Fh
     * does not report our requested mode, fail closed; shutdown restores.
     * This verification has NOT yet been tested inside Windows 3.1. */
    actual=win16_bios_current_mode();
    pal_boottrace_hex("BIOS ACTUAL",actual);
    pal_boottrace(actual==wanted ? "BIOS VERIFY OK" : "BIOS VERIFY FAIL");
    return actual == wanted;
}
#ifndef PAL_WIN31_S3
static int win16_set_mode(void *ctx, unsigned width, unsigned height)
{
    PAL_Win16Video *w=(PAL_Win16Video *)ctx;
    unsigned wanted;
    pal_boottrace("BIOS MODE ENTER");
    if (!w || !w->aperture_selector ||
        !((width==640u && (height==400u || height==480u)) ||
          (w->allow_800 && width==800u && height==600u))) {
        pal_boottrace("BIOS PRECHECK FAIL");
        return 0;
    }
    wanted=width==800u ? ET4K_BIOS_800X600X8 :
           height==400u ? ET4K_BIOS_640X400X8 : ET4K_BIOS_640X480X8;
    return win16_set_checked_mode(w,wanted);
}
static int win16_set_mode12(void *ctx)
{
    return win16_set_checked_mode((PAL_Win16ET4K *)ctx,0x12u);
}
#endif
static void win16_restore(void *ctx)
{
    PAL_Win16Video *w=(PAL_Win16Video *)ctx;
    if (!w || !w->bios_mode_attempted || !w->previous_valid) return;
    pal_boottrace_hex("BIOS RESTORE REQUEST",w->saved_bios_mode);
    win16_bios_set(w->saved_bios_mode);
    pal_boottrace("BIOS RESTORE RETURN");
    w->previous_valid=0;
    w->bios_mode_attempted=0;
}

static int win16_video_open(PAL_Win16Video *w)
{
    HMODULE kernel;
    FARPROC entry;
    unsigned selector;
    if (!w) return 0;
    /* KERNEL.174 (__A000H) exports a selector as the LOW WORD of an
     * address, not a function to call. Do not dereference 'entry'. */
    kernel=GetModuleHandle("KERNEL");
    if (!kernel) return 0;
    entry=GetProcAddress(kernel,"__A000H");
    if (!entry) return 0;
    selector=(unsigned)((unsigned long)entry & 65535UL);
    if (!selector) return 0;
    w->aperture_selector=selector;
    w->allow_800=0;
    w->saved_bios_mode=0;
    w->previous_valid=0;
    w->bios_mode_attempted=0;
    return 1;
}

#ifdef PAL_WIN31_S3
static unsigned win16_in_word(void *ctx,unsigned port)
{
    (void)ctx;
    return inpw(port);
}
static void win16_out_word(void *ctx,unsigned port,unsigned value)
{
    (void)ctx;
    outpw(port,value);
}
/* Engine commands are synchronous and issued only in task drawing
 * paths, not the timer cursor compositor. Log first failure once. */
static void win16_engine_fault(void *ctx,unsigned stage,unsigned status,unsigned submitted)
{
    (void)ctx; (void)stage; (void)status; (void)submitted;
    pal_boottrace("S3 ENGINE TIMEOUT");
    pal_boottrace_hex("S3 ENGINE STAGE",stage);
    pal_boottrace_hex("S3 ENGINE STATUS",status);
    pal_boottrace_hex("S3 ENGINE SUBMITTED",submitted);
}
static int win16_s3_set_mode(void *ctx,unsigned mode)
{
    return mode==S3TRIO_BIOS_640X480X8 &&
        win16_set_checked_mode((PAL_Win16Video *)ctx,mode);
}
/* VDD reentry: BIOS bit 7 requests preservation of framebuffer data.
 * Do not log or overwrite the original desktop-exit BIOS mode. */
static int win16_s3_resume_mode(void *ctx,unsigned mode)
{
    PAL_Win16Video *w=(PAL_Win16Video *)ctx;
    if (!w || !w->bios_mode_attempted || mode!=S3TRIO_BIOS_640X480X8)
        return 0;
    win16_bios_set(mode|0x80u);
    return (win16_bios_current_mode()&0x7fu)==mode;
}
int pal_win16_s3_port(PAL_Win16Video *w,S3TrioPort *out)
{
    if (!out || !win16_video_open(w)) return 0;
    out->cookie=w;
    out->in_port=win16_in; out->out_port=win16_out;
    out->mem_read=win16_read; out->mem_write=win16_write;
    out->mem_read_block=win16_read_block; out->mem_write_block=win16_write_block;
    out->set_mode=win16_s3_set_mode; out->resume_mode=win16_s3_resume_mode;
    out->restore=win16_restore;
    out->in_word=win16_in_word; out->out_word=win16_out_word;
    out->engine_fault=win16_engine_fault;
    return 1;
}
#else
int pal_win16_et4k_port(PAL_Win16ET4K *w,ET4K_Port *out)
{
    if (!out || !win16_video_open(w)) return 0;
    out->cookie=w;
    out->in_port=win16_in;
    out->out_port=win16_out;
    out->mem_read=win16_read;
    out->mem_write=win16_write;
    out->mem_fill=win16_fill;
    out->mem_read_block=win16_read_block;
    out->mem_write_block=win16_write_block;
    out->set_mode=win16_set_mode;
    out->restore=win16_restore;
    out->query_capacity=0; /* Never guess VRAM from register bits. */
    out->query_mode=win16_query_mode; /* Authorization, not firmware proof. */
    return 1;
}


/* Both backends use the same KERNEL selector, BIOS save/restore and
 * raw port callbacks. The VGA backend owns all plane/register policy. */
void pal_win16_planar_port(const ET4K_Port *base,PAL_VgaPlanarPort *out)
{
    out->ports.cookie=base->cookie;
    out->ports.in_port=base->in_port;
    out->ports.out_port=base->out_port;
    out->mem_read=base->mem_read;
    out->mem_write=base->mem_write;
    out->set_mode12=win16_set_mode12;
    out->restore=base->restore;
}

int pal_win16_et4k_crtc37_advisory(const ET4K_Port *io,
                                    ET4K_Crtc37 *result,
                                    int ports_authorized)
{
    /* The Windows 3.1 stock VGA VDD traps graphics operations in enhanced
     * mode. A DOS test cannot establish safety of raw Win16 port accesses.
     * Even in Standard mode, callers must authorize port access explicitly. */
    if (!ports_authorized || (GetWinFlags() & 0x0020u) != 0u) return 0;
    return et4k_crtc37_snapshot(io,result);
}

int pal_win16_et4k_profile_plan(PAL_ET4KPlan *plan)
{
    unsigned kib;
    unsigned long flags;
    char display[96];
    if (!plan) return 0;
    /* Windows 3.1 DDK supports reading display configuration using the
     * GetPrivateProfile* APIs. Profile values are operator-supplied, NOT
     * proof of installed VRAM or actual VDD compatibility. This path
     * never opens the hardware or invokes the BIOS. */
    kib=(unsigned)GetPrivateProfileInt("Palettium","VRAMKiB",0,"SYSTEM.INI");
    if (kib!=256u && kib!=512u && kib!=1024u) return 0;
    display[0]=0;
    (void)GetPrivateProfileString("386Enh","display","",display,
                                  sizeof(display),"SYSTEM.INI");
    flags=(unsigned long)GetWinFlags();
    if (!pal_et4k_plan(plan,(unsigned long)kib*1024UL,0UL,flags,display))
        return 0;
#ifdef PAL_WIN31_UNIFIED
    /* Same explicit profile selection for GDIINFO and physical Enable.
     * Do not probe hardware here. Only the DOS-verified 512KiB reference
     * configuration is eligible; this is not a VDD compatibility claim. */
    {
        unsigned request=(unsigned)GetPrivateProfileInt("Palettium",
                                      "Experimental800",0,"SYSTEM.INI");
        unsigned planar=(unsigned)GetPrivateProfileInt("Palettium",
                                      "Experimental16",0,"SYSTEM.INI");
        if (request || planar) {
            char grabber[32];
            unsigned n,key;
            n=(unsigned)GetPrivateProfileString("boot","386grabber","",
                                      grabber,sizeof(grabber),"SYSTEM.INI");
            key=(unsigned)GetPrivateProfileInt("Palettium",
                                      "EnhancedStartup",0,"SYSTEM.INI");
            if (request>1u || planar>1u || (request && planar) ||
                n>=sizeof(grabber)-1u ||
                !pal_win31_enh_startup_permitted(flags,kib,key,display,grabber) ||
                GetPrivateProfileInt("Palettium","EnhancedHook",0,"SYSTEM.INI")!=4403 ||
                GetPrivateProfileInt("Palettium","EnhancedRepaint",0,"SYSTEM.INI")!=4404 ||
                GetPrivateProfileInt("Palettium","EnhancedRuntime",2,"SYSTEM.INI")!=2)
                return 0;
            if (planar) {
                plan->mode.width=640u;
                plan->mode.height=480u;
                plan->mode.format=RG_FMT_INDEX4;
                plan->bios_mode=0x12u;
                plan->framebuffer_bytes=153600UL;
            } else {
                plan->mode.width=800u;
                plan->mode.height=600u;
                plan->bios_mode=ET4K_BIOS_800X600X8;
                plan->framebuffer_bytes=480000UL;
            }
        }
    }
#endif
    return 1;
}

#endif /* PAL_WIN31_S3 */
