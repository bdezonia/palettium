/* SPDX-License-Identifier: Apache-2.0 */
/* PALVCTX: destructive TEST of base-VGA contexts in disposable real DOS.
 * No Windows/VDM use, no SVGA capacity detection, no VESA. */
#include <stdio.h>
#include <string.h>
#include <conio.h>
#include <dos.h>
#include "vga_planes.h"

#define N PAL_VGA_PLANE_BYTES
#define TOTAL PAL_VGA_MEMORY_BYTES
#define SEQ 0x3c4u
#define GC 0x3ceu
#define SEED_ADDR 0x2a35u
#define ORACLE_ADDR 0x1234u

static rg_u8 workspace[1025];
static rg_u8 text_page[4000];
static unsigned cursor_shape, cursor_pos;
static PAL_VgaRegisterState registers, verification;
static FILE *logfile;
typedef struct Result {
    unsigned mode, actual, seq4, gc5, gc6;
    const char *stage;
    rg_offset captured, mismatch;
    unsigned want, got, mismatch_valid;
    rg_u8 expected_latch[4], captured_latch[4], after_capture[4], after_restore[4];
    unsigned capture_ok, restore_ok, reg_ok;
} Result;
static Result result;

#ifdef PAL_VCTX_HOST_MOCK
extern rg_u8 mock_vctx_ap_read(unsigned);
extern void mock_vctx_ap_write(unsigned, rg_u8);
#endif

static rg_u8 raw_read(unsigned off)
{
#ifdef PAL_VCTX_HOST_MOCK
    return mock_vctx_ap_read(off);
#else
    const volatile rg_u8 __far *p = (const volatile rg_u8 __far *)MK_FP(0xa000,off);
    return *p;
#endif
}
static void raw_write(unsigned off, rg_u8 value)
{
#ifdef PAL_VCTX_HOST_MOCK
    mock_vctx_ap_write(off, value);
#else
    volatile rg_u8 __far *p = (volatile rg_u8 __far *)MK_FP(0xa000,off);
    *p = value;
#endif
}
static rg_u8 port_in(void *cookie, unsigned port)
{
    (void)cookie;
    return (rg_u8)inp(port);
}
static void port_out(void *cookie, unsigned port, rg_u8 value)
{
    (void)cookie;
    outp(port,value);
}
static int ap_read(void *cookie, unsigned off, rg_u8 *dst, unsigned n)
{
    unsigned i;
    (void)cookie;
    if (!n || (rg_offset)off+n > N) return 0;
    for (i=0; i<n; ++i) dst[i]=raw_read(off+i);
    return 1;
}
static int ap_write(void *cookie, unsigned off, const rg_u8 *src, unsigned n)
{
    unsigned i;
    (void)cookie;
    if (!n || (rg_offset)off+n > N) return 0;
    for (i=0; i<n; ++i) raw_write(off+i,src[i]);
    return 1;
}
static const PAL_VgaPlaneIo io = { { 0, port_in, port_out }, ap_read, ap_write };

static void reset_regs(union REGS *r)
{
    memset(r,0,sizeof(*r));
}
static unsigned mode_query(unsigned *columns, unsigned *page)
{
    union REGS r;
    reset_regs(&r);
    r.h.ah=0x0f;
    int86(0x10,&r,&r);
    if(columns) *columns=r.h.ah;
    if(page) *page=r.h.bh;
    return r.h.al&0x7fu;
}
static void set_mode(unsigned mode)
{
    union REGS r;
    reset_regs(&r);
    r.h.al=(unsigned char)mode;
    int86(0x10,&r,&r);
}
static int under_windows(void)
{
    union REGS r;
    reset_regs(&r);
    r.x.ax=0x160a;
    int86(0x2f,&r,&r);
    if(r.x.ax==0) return 1; /* Win3.1+ standard/enhanced */
    reset_regs(&r);
    r.x.ax=0x1600;
    int86(0x2f,&r,&r);
    return r.h.al!=0 && r.h.al!=0x80u;
}
static int ordinary_text(void)
{
    unsigned cols,page,mode=mode_query(&cols,&page);
    const volatile rg_u8 __far *rows=(const volatile rg_u8 __far *)MK_FP(0x40,0x84);
    return mode==3u && cols==80u && page==0 && *rows==24u;
}
static void save_text(void)
{
    const volatile rg_u8 __far *p=(const volatile rg_u8 __far *)MK_FP(0xb800,0);
    union REGS r;
    unsigned i;
    for(i=0;i<sizeof(text_page);++i) text_page[i]=p[i];
    reset_regs(&r); r.h.ah=3;
    int86(0x10,&r,&r);
    cursor_shape=r.x.cx; cursor_pos=r.x.dx;
}
static int restore_text(void)
{
    volatile rg_u8 __far *p;
    union REGS r;
    unsigned i;
    set_mode(3);
    if(!ordinary_text()) return 0;
    p=(volatile rg_u8 __far *)MK_FP(0xb800,0);
    for(i=0;i<sizeof(text_page);++i) p[i]=text_page[i];
    reset_regs(&r); r.h.ah=1; r.x.cx=cursor_shape;
    int86(0x10,&r,&r);
    reset_regs(&r); r.h.ah=2; r.x.dx=cursor_pos;
    int86(0x10,&r,&r);
    for(i=0;i<sizeof(text_page);++i) if(p[i]!=text_page[i]) return 0;
    reset_regs(&r); r.h.ah=3;
    int86(0x10,&r,&r);
    return r.x.cx==cursor_shape && r.x.dx==cursor_pos;
}
static unsigned reg_read(unsigned port,unsigned index)
{
    unsigned old=inp(port),value;
    outp(port,index);
    value=(unsigned)inp(port)==index ? (unsigned)inp(port+1u) : 256u;
    outp(port,old);
    if((unsigned)inp(port)!=old) return 256u;
    return value;
}
static int reg_write(unsigned port,unsigned index,unsigned value)
{
    unsigned old=inp(port);
    int ok;
    outp(port,index);
    if((unsigned)inp(port)!=index) { outp(port,old); return 0; }
    outp(port+1u,value);
    ok=(unsigned)inp(port+1u)==value;
    outp(port,old);
    return ok && (unsigned)inp(port)==old;
}

/* Independent reference path: no calls into the tested plane routines.
 * Only in verified blanked standard VGA mode. Preserve original values
 * and selectors. Explicitly set raw plane mapping from port facts. */
static const unsigned ports[8]={SEQ,SEQ,GC,GC,GC,GC,GC,GC};
static const unsigned indices[8]={2,4,1,3,4,5,6,8};
static const unsigned masks[8]={15,14,15,31,3,0x1b,15,255};
static const unsigned direct[8]={0,6,0,0,0,0,5,255};
typedef struct RefMap { unsigned old[8],seqi,gci; } RefMap;

static int map_save(RefMap *m)
{
    unsigned i;
    m->seqi=inp(SEQ); m->gci=inp(GC);
    for(i=0;i<8u;++i) {
        m->old[i]=reg_read(ports[i],indices[i]);
        if(m->old[i]>255u) return 0;
    }
    return 1;
}
static int map_matches(const RefMap *m)
{
    unsigned i;
    if((unsigned)inp(SEQ)!=m->seqi || (unsigned)inp(GC)!=m->gci) return 0;
    for(i=0;i<8u;++i)
        if(reg_read(ports[i],indices[i])!=m->old[i]) return 0;
    return 1;
}
static int reference_set(const RefMap *m,unsigned which,unsigned value)
{
    return reg_write(ports[which],indices[which],
                     (m->old[which]&~masks[which])|value);
}
static int map_enter(const RefMap *m)
{
    unsigned i;
    for(i=0;i<8u;++i)
        if(!reference_set(m,i,direct[i])) return 0;
    return 1;
}
static int map_exit(const RefMap *m)
{
    unsigned i;
    int ok=reference_set(m,0,0);
    for(i=1;i<8u;++i)
        if(!reg_write(ports[i],indices[i],m->old[i])) ok=0;
    if(!reg_write(SEQ,2,m->old[0])) ok=0;
    outp(SEQ,m->seqi); outp(GC,m->gci);
    return ok && map_matches(m);
}

static rg_u8 pattern(unsigned plane,unsigned addr,unsigned variant)
{
    return (rg_u8)(addr ^ (addr>>8) ^ (plane*0x59u) ^ (variant*0xa7u));
}
static void mismatch(rg_offset off, unsigned want,unsigned got)
{
    if(!result.mismatch_valid) {
        result.mismatch_valid=1; result.mismatch=off;
        result.want=want; result.got=got;
    }
}
static int store_read(void *cookie,rg_offset off,rg_u8 *out,unsigned n)
{
    unsigned i;
    (void)cookie;
    if(!n || off>=TOTAL || (rg_offset)n>TOTAL-off) return 0;
    for(i=0;i<n;++i,++off)
        out[i]=pattern((unsigned)(off>>16),(unsigned)(off&65535UL),0);
    return 1;
}
static int store_check(void *cookie,rg_offset off,const rg_u8 *in,unsigned n)
{
    unsigned i;
    (void)cookie;
    if(!n || off!=result.captured || off>=TOTAL || (rg_offset)n>TOTAL-off) return 0;
    for(i=0;i<n;++i,++off) {
        unsigned want=pattern((unsigned)(off>>16),(unsigned)(off&65535UL),0);
        if(in[i]!=want) { mismatch(off,want,in[i]); return 0; }
        ++result.captured;
    }
    return 1;
}
static const RG_VideoStore store = {0,TOTAL,store_read,store_check};

static int seed(unsigned variant,const RefMap *m)
{
    unsigned p;
    rg_offset k;
    int ok=map_enter(m);
    for(p=0;ok && p<4u;++p) {
        ok=reference_set(m,0,1u<<p);
        if(ok)
            for(k=0;k<N;++k) raw_write((unsigned)k,pattern(p,(unsigned)k,variant));
    }
    if(ok) {
        ok=reference_set(m,4,0);
        if(ok) (void)raw_read(SEED_ADDR); /* load all four known latches */
    }
    if(!map_exit(m)) ok=0;
    return ok;
}

/* Independent observation of latch contents BEFORE any physical
 * reads. The oracle address is distinct from the tested scratch and
 * known from the controlled pattern. Then independently check every
 * plane byte, including the actual diagnostic scratch address. */
static int inspect(const RefMap *m,rg_u8 *latch)
{
    unsigned p;
    rg_offset k;
    int ok=map_enter(m), equal=1, dumped=0;
    if(ok && reference_set(m,0,15u) && reference_set(m,5,1u)) {
        raw_write(ORACLE_ADDR,0);
        dumped=1;
        for(p=0;p<4u;++p) {
            if(!reference_set(m,4,p)) { ok=0; break; }
            latch[p]=raw_read(ORACLE_ADDR);
            if(latch[p]!=result.expected_latch[p]) equal=0;
        }
    } else ok=0;
    if(dumped) {
        /* Best effort restore oracle bytes even after a selector error. */
        if(!reference_set(m,5,0)) ok=0;
        else for(p=0;p<4u;++p) {
            if(!reference_set(m,0,1u<<p)) ok=0;
            else raw_write(ORACLE_ADDR,pattern(p,ORACLE_ADDR,0));
        }
    }
    for(p=0;ok && p<4u;++p) {
        ok=reference_set(m,4,p);
        for(k=0;ok && k<N;++k) {
            unsigned v=raw_read((unsigned)k), want=pattern(p,(unsigned)k,0);
            if(v!=want) { mismatch(p*N+k,want,v); ok=0; }
        }
    }
    if(!map_exit(m)) ok=0;
    return ok && equal;
}

static int supported_layout(unsigned mode)
{
    result.seq4=reg_read(SEQ,4);
    result.gc5=reg_read(GC,5);
    result.gc6=reg_read(GC,6);
    if(result.seq4>255u || result.gc5>255u || result.gc6>255u) return 0;
    if(mode==3u) return (result.seq4&0x0cu)==0u &&
                       (result.gc5&0x10u) && (result.gc6&0x0cu)==0x0cu;
    if(mode==0x12u) return (result.seq4&0x0cu)==4u &&
                          !(result.gc5&0x7bu) && (result.gc6&15u)==5u;
    return (result.seq4&8u) && (result.gc5&0x40u) &&
           (result.gc6&0x0cu)==4u;
}
static int run_case(unsigned mode,unsigned scratch_addr)
{
    RefMap map;
    PAL_VgaLatchScratch scratch;
    PAL_VgaLatchImage latches;
    unsigned p, clock;
    memset(&result,0,sizeof(result));
    result.mode=mode; result.stage="BIOS mode";
    set_mode(mode);
    result.actual=mode_query(NULL,NULL);
    if(result.actual!=mode) return 0;
    result.stage="BIOS layout";
    if(!supported_layout(mode)) return 0;
    result.stage="blank";
    clock=reg_read(SEQ,1);
    if(!(inp(0x3cc)&2u) || (reg_read(SEQ,0)&3u)!=3u || clock>255u ||
       !reg_write(SEQ,1,clock|0x20u)) return 0;
    result.stage="reference mapping";
    if(!map_save(&map)) return 0;
    scratch.address=scratch_addr;
    for(p=0;p<4u;++p) {
        scratch.original[p]=pattern(p,scratch_addr,0);
        result.expected_latch[p]=pattern(p,SEED_ADDR,0);
    }
    result.stage="reference seed";
    if(!seed(0,&map)) return 0;
    result.stage="capture";
    if(!pal_vga_capture_planes(&io,&store,workspace,sizeof(workspace),&scratch,&latches))
        return 0;
    memcpy(result.captured_latch,latches.bytes,4);
    if(!latches.valid || result.captured!=TOTAL ||
       memcmp(latches.bytes,result.expected_latch,4) || !map_matches(&map)) return 0;
    result.stage="capture physical oracle";
    if(!inspect(&map,result.after_capture)) return 0;
    result.capture_ok=1;
    result.stage="reference overwrite";
    if(!seed(1,&map)) return 0;
    result.stage="restore";
    if(!pal_vga_restore_planes(&io,&store,workspace,sizeof(workspace),scratch_addr,&latches) ||
       !map_matches(&map)) return 0;
    result.stage="restore physical oracle";
    if(!inspect(&map,result.after_restore)) return 0;
    result.restore_ok=1;
    if(mode==0x12u) {
        result.stage="VGA register capture/replay";
        if(!pal_vga_register_capture(&io.ports,&registers) ||
           !reg_write(GC,8,registers.gc[8]^0xffu)) return 0;
        outp(0x3c8,0); outp(0x3c6,registers.pel_mask^0xffu);
        if(!pal_vga_register_restore(&io.ports,&registers,1,&verification)) return 0;
        result.reg_ok=1;
    }
    result.stage="PASS";
    return 1;
}
static void dump_latch(const char *name,const rg_u8 *b)
{
    fprintf(logfile,"%s=%02X,%02X,%02X,%02X\n",name,
            (unsigned)b[0],(unsigned)b[1],(unsigned)b[2],(unsigned)b[3]);
}
static void report(int ok)
{
    fprintf(logfile,"Mode %02X actual=%02X SR04=%02X GC05=%02X GC06=%02X\n",
            result.mode,result.actual,result.seq4,result.gc5,result.gc6);
    fprintf(logfile,"Capture bytes=%lu capture=%u restore=%u register replay=%u\n",
            result.captured,result.capture_ok,result.restore_ok,result.reg_ok);
    dump_latch("Expected latches",result.expected_latch);
    dump_latch("Captured latches",result.captured_latch);
    dump_latch("Latches after capture",result.after_capture);
    dump_latch("Latches after restore",result.after_restore);
    if(result.mismatch_valid)
        fprintf(logfile,"Mismatch plane-major offset=%lu expected=%02X actual=%02X\n",
                result.mismatch,result.want,result.got);
    fprintf(logfile,"%s: mode %02X phase=%s\n",ok?"PASS":"FAIL",result.mode,result.stage);
}
int main(int argc,char **argv)
{
    static const unsigned modes[3]={3u,0x12u,0x13u};
    static const unsigned scratch[3]={65535u,0u,32769u};
    unsigned i;
    int ok, text_ok=1, code=0;
    logfile=fopen("PALVCTX.TXT","w");
    if(!logfile) { puts("Unable to open PALVCTX.TXT"); return 2; }
    fprintf(logfile,"PALETTIUM PALVCTX BUILD v0206\n");
    if(argc!=2 || strcmp(argv[1],"256")) {
        fprintf(logfile,"FAIL: usage PALVCTX 256; confirmed base VGA 256KiB only\n");
        code=2;
    } else if(under_windows()) {
        fprintf(logfile,"FAIL: Windows detected; run outside Windows\n");
        code=2;
    } else if(!ordinary_text()) {
        fprintf(logfile,"FAIL: initial BIOS mode 03 page 0 80x25 required\n");
        code=2;
    } else {
        save_text();
        for(i=0;i<3u;++i) {
            fprintf(logfile,"Starting mode %02X scratch=%u\n",modes[i],scratch[i]);
            if(fflush(logfile)!=0) { code=2; break; }
            ok=run_case(modes[i],scratch[i]);
            text_ok=restore_text();
            report(ok);
            fprintf(logfile,"Text restored=%s\n",text_ok?"03 page 0":"FAILED");
            if(!ok || !text_ok) { code=1; break; }
        }
    }
    fprintf(logfile,"Result exit code=%d\n",code);
    if(fclose(logfile)!=0) code=2;
    if(text_ok) printf("PALVCTX result=%d. See PALVCTX.TXT\n",code);
    return code;
}
