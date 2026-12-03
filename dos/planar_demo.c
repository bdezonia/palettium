/* Palettium DOS VGA planar experiment. ONLY on a recoverable VGA-compatible
 * VM, outside Windows. Do not infer support for Windows or a larger mode. */
#include <stdio.h>
#include <string.h>
#include <conio.h>
#include <dos.h>
#include "planar4.h"
#include "vga_palette.h"
#include "rg_fixed16.h"

static RG_Device device;
static PAL_Planar4 planar;
static FILE *logfile;

static unsigned bios_mode(void)
{
    union REGS r;
    memset(&r,0,sizeof(r));
    r.h.ah=0x0f;
    int86(0x10,&r,&r);
    return r.h.al;
}
static void bios_set(unsigned mode)
{
    union REGS r;
    memset(&r,0,sizeof(r));
    r.h.al=(unsigned char)mode;
    int86(0x10,&r,&r);
}
static unsigned reg_read(unsigned port,unsigned index)
{
    unsigned old=(unsigned)inp(port);
    unsigned value;
    outp(port,index);
    value=(unsigned)inp(port+1u);
    outp(port,old);
    return value;
}
static void reg_write(unsigned port,unsigned index,unsigned value)
{
    outp(port,index);
    outp(port+1u,value);
}
static rg_u8 plane_read(void *cookie,unsigned plane,unsigned addr)
{
    const volatile rg_u8 __far *p;
    (void)cookie;
    reg_write(0x3ce,4,plane);
    p=(const volatile rg_u8 __far *)MK_FP(0xa000,addr);
    return *p;
}
static void plane_write(void *cookie,unsigned plane,unsigned addr,rg_u8 v)
{
    volatile rg_u8 __far *p;
    (void)cookie;
    reg_write(0x3c4,2,1u<<plane);
    p=(volatile rg_u8 __far *)MK_FP(0xa000,addr);
    *p=v;
}
static int verify_organization(void)
{
    unsigned crtc=(inp(0x3cc)&1)?0x3d4u:0x3b4u;
    unsigned seq=reg_read(0x3c4,4);
    unsigned gc5=reg_read(0x3ce,5),gc6=reg_read(0x3ce,6);
    unsigned c13=reg_read(crtc,0x13),c14=reg_read(crtc,0x14);
    unsigned c17=reg_read(crtc,0x17);
    fprintf(logfile,"SEQ04=%02X GC05=%02X GC06=%02X CRTC13=%02X 14=%02X 17=%02X\n",
            seq,gc5,gc6,c13,c14,c17);
    /* VGA planar memory, read mode 0, write mode 0, A000 64K,
     * normal byte scanout with 80 addresses per plane per row. */
    return (seq&0x0cu)==4u && (gc5&0x7bu)==0u &&
           (gc6&0x0fu)==5u && c13==40u &&
           !(c14&0x60u) && (c17&0x40u);
}
static rg_u8 pattern(rg_offset p)
{
    return (rg_u8)(p^(p>>8)^((p>>16)*29UL));
}
/* Write through the shared logical byte interface; independently reconstruct
 * expected physical plane bytes, then read back through both interfaces. */
static int verify_memory(void)
{
    rg_offset p;
    unsigned address,plane,k,want,got;
    for (p=0;p<153600UL;++p) rg_write_byte(&device,p,pattern(p));
    for (plane=0;plane<4;++plane)
        for (address=0;address<38400u;++address) {
            want=0;
            for (k=0;k<8;++k) {
                rg_offset pixel=(rg_offset)address*8UL+k;
                unsigned color=(pattern(pixel/2UL)>>((k&1u)?0u:4u))&15u;
                if (color&(1u<<plane)) want|=128u>>k;
            }
            got=plane_read(0,plane,address);
            if (got!=want) {
                fprintf(logfile,"FAIL: physical plane=%u addr=%u expected=%02X actual=%02X\n",
                        plane,address,want,got);
                return 0;
            }
        }
    for (p=0;p<153600UL;++p)
        if (rg_read_byte(&device,p)!=pattern(p)) {
            fprintf(logfile,"FAIL: logical readback offset=%lu\n",(unsigned long)p);
            return 0;
        }
    fprintf(logfile,"PASS: all 153600 logical bytes and 153600 physical plane bytes.\n");
    return 1;
}
static unsigned bios_pixel(unsigned x,unsigned y)
{
    union REGS r;
    memset(&r,0,sizeof(r));
    r.h.ah=0x0d;
    r.x.cx=x; r.x.dx=y;
    int86(0x10,&r,&r);
    return r.h.al;
}
static void draw_chart(void)
{
    unsigned x,y;
    for (y=0;y<16;++y)
        for (x=0;x<16;++x)
            rg_software_fill(&device,(int)(x*40u),(int)(y*30u),
                             40,30,(x+y)&15u);
    rg_software_line(&device,0,0,639,0,15);
    rg_software_line(&device,0,479,639,479,15);
    rg_software_line(&device,0,0,0,479,15);
    rg_software_line(&device,639,0,639,479,15);
}
static int verify_chart(void)
{
    unsigned x,y,got,expected;
    /* BIOS independent pixel readback of 16x16 tile centers. No direct
     * VRAM writes follow these BIOS calls; register state may change. */
    for (y=0;y<16;++y)
        for (x=0;x<16;++x) {
            got=bios_pixel(x*40u+20u,y*30u+15u);
            expected=(x+y)&15u;
            if (got!=expected) {
                fprintf(logfile,"FAIL: BIOS pixel (%u,%u) expected=%u actual=%u\n",
                        x*40u+20u,y*30u+15u,expected,got);
                return 0;
            }
        }
    fprintf(logfile,"PASS: BIOS readback of 256 tile centers.\n");
    return 1;
}
/* Palette-only follow-up: compact chart, no repeat of the exhaustive
 * v0137 storage pass. Reuse the shared renderer with raw INDEX4. */
static rg_u8 palette_in(void *cookie,unsigned port)
{
    (void)cookie;
    return (rg_u8)inp(port);
}
static void palette_out(void *cookie,unsigned port,rg_u8 value)
{
    (void)cookie;
    outp(port,value);
}
static void log_palette(const PAL_VgaPaletteState *s)
{
    unsigned i;
    fprintf(logfile,"AC10=%02X AC12=%02X AC14=%02X DACMASK=%02X\n",
            (unsigned)s->mode,(unsigned)s->plane_enable,
            (unsigned)s->color_select,(unsigned)s->pixel_mask);
    for(i=0;i<16u;++i)
        fprintf(logfile,"Color %02u AC=%02X DAC=%02X,%02X,%02X\n",i,
                (unsigned)s->attribute[i],(unsigned)s->dac[i][0],
                (unsigned)s->dac[i][1],(unsigned)s->dac[i][2]);
}
static int draw_palette_chart(void)
{
    PAL_VgaPaletteIo io;
    PAL_VgaPaletteState state;
    const RG_ColorTable *table=rg_fixed16_reference_table();
    unsigned i,x,y,got;
    int result;
    io.cookie=0; io.in_port=palette_in; io.out_port=palette_out;
    fprintf(logfile,"Programming explicit reference fixed16 palette.\n");
    fflush(logfile);
    result=pal_vga_palette_program(&io,table,&state);
    if(result) log_palette(&state);
    if(result!=1) {
        fprintf(logfile,"FAIL: palette programming result=%d\n",result);
        return 0;
    }
    fprintf(logfile,"PASS: 16 identity AC entries, 48 DAC components, all planes enabled.\n");
    fflush(logfile);
    /* 4x4 chart centered on black background. Thin white separators
     * outline index 0; numerically ordered row-major swatches. */
    for(i=0;i<16u;++i) {
        x=192u+(i%4u)*64u; y=144u+(i/4u)*48u;
        rg_software_fill(&device,(int)x+1,(int)y+1,62,46,i);
        rg_software_line(&device,(int)x,(int)y,(int)x+63,(int)y,15);
        rg_software_line(&device,(int)x,(int)y+47,(int)x+63,(int)y+47,15);
        rg_software_line(&device,(int)x,(int)y,(int)x,(int)y+47,15);
        rg_software_line(&device,(int)x+63,(int)y,(int)x+63,(int)y+47,15);
    }
    for(i=0;i<16u;++i) {
        x=192u+(i%4u)*64u+32u; y=144u+(i/4u)*48u+24u;
        got=bios_pixel(x,y);
        if(got!=i) {
            fprintf(logfile,"FAIL: palette tile %u BIOS pixel=%u\n",i,got);
            return 0;
        }
    }
    fprintf(logfile,"PASS: BIOS readback of 16 palette tile centers.\n");
    result=pal_vga_palette_verify(&io,table,&state);
    if(result!=1) {
        if(result) log_palette(&state);
        fprintf(logfile,"FAIL: palette changed after chart, result=%d\n",result);
        return 0;
    }
    fprintf(logfile,"PASS: palette unchanged after chart and BIOS pixel reads.\n");
    return 1;
}
static void wait_q(void)
{
    int k;
    for (;;) {
        k=getch();
        if (!k || k==0xe0) { (void)getch(); continue; }
        if (k=='q' || k=='Q') return;
    }
}
static int run(int argc,char **argv)
{
    int ok=0,palette_only;
    unsigned actual;
    if ((argc!=2 && argc!=3) ||
        (argc==3 && strcmp(argv[2],"PALETTE")) ||
        (strcmp(argv[1],"256") && strcmp(argv[1],"512") &&
         strcmp(argv[1],"1024"))) {
        puts("Usage: PALPLAN 256 | 512 | 1024 [PALETTE] (actual VRAM KiB)");
        fprintf(logfile,"FAIL: invalid configuration arguments.\n");
        return 2;
    }
    palette_only=argc==3;
    fprintf(logfile,"Configured VRAM KiB=%s test=%s\n",argv[1],
            palette_only?"PALETTE":"FULL");
    if (bios_mode()!=3u) {
        fprintf(logfile,"FAIL: plain DOS BIOS mode 03h required.\n");
        return 2;
    }
    puts("Testing VGA 640x480x16. Wait for the chart; press Q to exit.");
    puts("Take an 86Box screenshot before Q. Report: PALPLAN.TXT.");
    fprintf(logfile,"Trying BIOS 12h, 640x480x16.\n");
    fflush(stdout);
    if (fflush(logfile)!=0 || ferror(logfile)) return 1;
    bios_set(0x12u);
    actual=bios_mode();
    fprintf(logfile,"BIOS request=12 actual=%02X\n",actual);
    if (actual!=0x12u) fprintf(logfile,"FAIL: BIOS mode refused.\n");
    else if (!verify_organization())
        fprintf(logfile,"FAIL: unexpected planar layout registers; no aperture access.\n");
    else {
        /* Own graphics mode in DOS. Disable set/reset, select replace/no
         * rotate and all-bit writes; plane_write enables exactly one plane. */
        reg_write(0x3ce,1,0);
        reg_write(0x3ce,3,0);
        reg_write(0x3ce,8,0xff);
        if (!pal_planar4_bind(&planar,&device,640,480,0,plane_read,plane_write))
            fprintf(logfile,"FAIL: planar storage binding.\n");
        else {
            int displayed=0;
            if(palette_only) {
                ok=draw_palette_chart();
                displayed=ok;
            } else if(verify_memory()) {
                draw_chart();
                ok=verify_chart();
                displayed=1;
            }
            if(displayed) {
                fprintf(logfile,"Chart displayed; waiting for Q.\n");
                fflush(logfile);
                wait_q();
            }
        }
    }
    bios_set(3u);
    actual=bios_mode();
    fprintf(logfile,"BIOS restored=%02X\n",actual);
    return ok && actual==3u ? 0 : 1;
}
int main(int argc,char **argv)
{
    int result,failed;
    logfile=fopen("PALPLAN.TXT","w");
    if (!logfile) { puts("Cannot create PALPLAN.TXT; test not started."); return 1; }
    fprintf(logfile,"PALETTIUM PALPLAN BUILD v0142\n");
    result=run(argc,argv);
    fprintf(logfile,"Result exit code=%d\n",result);
    failed=fflush(logfile)!=0 || ferror(logfile);
    if (fclose(logfile)!=0) failed=1;
    if (failed) { puts("ERROR: PALPLAN.TXT may be incomplete."); return 1; }
    puts(result==0 ? "PASS: planar test; inspect chart visually." : "FAIL: see PALPLAN.TXT.");
    puts("Copy PALPLAN.TXT and screenshot back.");
    return result;
}
