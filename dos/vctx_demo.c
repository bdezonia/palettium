/* SPDX-License-Identifier: Apache-2.0 */
/* PALVCTX: destructive TEST of VGA/ET4000AX contexts in disposable real DOS.
 * No Windows/VDM use, no SVGA capacity detection, no VESA. */
#include <stdio.h>
#include <string.h>
#include <conio.h>
#include <dos.h>
#include "vga_planes.h"
#include "et4k_planes.h"
#include "vctx_access.h"
#include "vctx_qual.h"
#include "et4k_context.h"
#include "et4k_memory.h"
#include "rg_video_owner.h"

#define N PAL_VGA_PLANE_BYTES
#define TOTAL PAL_VGA_MEMORY_BYTES
#define SEQ 0x3c4u
#define GC 0x3ceu
#define SEED_ADDR 0x2a35u
#define ORACLE_ADDR 0x1234u

static rg_offset plane_size=N;
static int et4k;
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
    unsigned ext_valid, cr[6], sr[2], attr16, entry_bank;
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
typedef struct RefMap { unsigned old[8],seqi,gci,bank; } RefMap;

static int map_save(RefMap *m)
{
    unsigned i;
    m->seqi=inp(SEQ); m->gci=inp(GC);
    m->bank=et4k?(unsigned)inp(0x3cd):0;
    for(i=0;i<8u;++i) {
        m->old[i]=reg_read(ports[i],indices[i]);
        if(m->old[i]>255u) return 0;
    }
    return 1;
}
static int map_matches(const RefMap *m)
{
    unsigned i;
    if((unsigned)inp(SEQ)!=m->seqi || (unsigned)inp(GC)!=m->gci ||
       (et4k && (unsigned)inp(0x3cd)!=m->bank)) return 0;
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
static int reference_page(unsigned page)
{
    unsigned value;
    if(!et4k) return page==0;
    value=(page<<4)|page;
    outp(0x3cd,value);
    return (unsigned)inp(0x3cd)==value;
}
static int map_exit(const RefMap *m)
{
    unsigned i;
    int ok=reference_set(m,0,0);
    if(et4k) { outp(0x3cd,m->bank); if((unsigned)inp(0x3cd)!=m->bank) ok=0; }
    for(i=1;i<8u;++i)
        if(!reg_write(ports[i],indices[i],m->old[i])) ok=0;
    if(!reg_write(SEQ,2,m->old[0])) ok=0;
    outp(SEQ,m->seqi); outp(GC,m->gci);
    return ok && map_matches(m);
}

static rg_u8 pattern(unsigned plane,rg_offset addr,unsigned variant)
{
    return (rg_u8)(addr ^ (addr>>8) ^ ((addr>>16)*0x37u) ^ (plane*0x59u) ^ (variant*0xa7u));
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
    unsigned i,p;
    rg_offset addr;
    (void)cookie;
    if(!n || off>=4UL*plane_size || (rg_offset)n>4UL*plane_size-off) return 0;
    p=(unsigned)(off/plane_size); addr=off%plane_size;
    for(i=0;i<n;++i) {
        out[i]=pattern(p,addr,0);
        if(++addr==plane_size) { addr=0; ++p; }
    }
    return 1;
}
static int store_check(void *cookie,rg_offset off,const rg_u8 *in,unsigned n)
{
    unsigned i,p;
    rg_offset addr;
    (void)cookie;
    if(!n || off!=result.captured || off>=4UL*plane_size || (rg_offset)n>4UL*plane_size-off) return 0;
    p=(unsigned)(off/plane_size); addr=off%plane_size;
    for(i=0;i<n;++i,++off) {
        unsigned want=pattern(p,addr,0);
        if(in[i]!=want) { mismatch(off,want,in[i]); return 0; }
        ++result.captured;
        if(++addr==plane_size) { addr=0; ++p; }
    }
    return 1;
}
static RG_VideoStore store = {0,TOTAL,store_read,store_check};

static int seed(unsigned variant,const RefMap *m)
{
    unsigned p,page;
    rg_offset k,base;
    int ok=map_enter(m);
    for(p=0;ok && p<4u;++p) {
        ok=reference_set(m,0,1u<<p);
        for(page=0;ok && (rg_offset)page*N<plane_size;++page) {
            ok=reference_page(page);
            base=(rg_offset)page*N;
            if(ok)
                for(k=0;k<N;++k) raw_write((unsigned)k,pattern(p,base+k,variant));
        }
    }
    if(ok) {
        ok=reference_page(0) && reference_set(m,4,0);
        if(ok) (void)raw_read(SEED_ADDR); /* load all four known latches */
    }
    if(!map_exit(m)) ok=0;
    return ok;
}

/* Independent observation of latch contents BEFORE any physical
 * reads. The oracle address is distinct from the tested scratch and
 * known from the controlled pattern. Then independently check every
 * plane byte, including the actual diagnostic scratch address. */
static int inspect(const RefMap *m,rg_u8 *latch,unsigned variant)
{
    unsigned p,page;
    rg_offset k,base;
    int ok=map_enter(m), equal=1, dumped=0;
    if(ok && reference_page(0) && reference_set(m,0,15u) && reference_set(m,5,1u)) {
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
            else raw_write(ORACLE_ADDR,pattern(p,ORACLE_ADDR,variant));
        }
    }
    for(p=0;ok && p<4u;++p) {
        ok=reference_set(m,4,p);
        for(page=0;ok && (rg_offset)page*N<plane_size;++page) {
            ok=reference_page(page);
            base=(rg_offset)page*N;
            for(k=0;ok && k<N;++k) {
                unsigned v=raw_read((unsigned)k), want=pattern(p,base+k,variant);
                if(v!=want) { mismatch(p*plane_size+base+k,want,v); ok=0; }
            }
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
/* Explicit test-only KEY setup following BIOS mode set. Do not
 * guess or replay CR36/37. BIOS mode 03 recovery, not an attempt to
 * preserve pre-test extension KEY state. */
static int et_inventory(void)
{
    unsigned i,port=(inp(0x3cc)&1u)?0x3d4u:0x3b4u;
    outp(0x3bf,3); outp(port+4u,0xa0);
    for(i=0;i<6u;++i) {
        result.cr[i]=reg_read(port,0x32u+i);
        if(result.cr[i]>255u) return 0;
    }
    for(i=0;i<2u;++i) {
        result.sr[i]=reg_read(SEQ,6u+i);
        if(result.sr[i]>255u) return 0;
    }
    result.attr16=pal_vga_attr_read(&io.ports,port+6u,0x16u);
    result.entry_bank=inp(0x3cd);
    result.ext_valid=1;
    return !(result.cr[4]&0x30u);
}
static int run_case(unsigned mode,rg_offset scratch_addr)
{
    RefMap map;
    PAL_VgaLatchScratch scratch;
    PAL_VgaLatchImage latches;
    unsigned p, clock;
    int layout_ok;
    memset(&result,0,sizeof(result));
    result.mode=mode; result.stage="BIOS mode";
    set_mode(mode);
    result.actual=mode_query(NULL,NULL);
    if(result.actual!=mode) return 0;
    result.stage="BIOS layout";
    layout_ok=supported_layout(mode);
    if(!layout_ok && !et4k) return 0;
    result.stage="blank";
    clock=reg_read(SEQ,1);
    if(!(inp(0x3cc)&2u) || (reg_read(SEQ,0)&3u)!=3u || clock>255u ||
       !reg_write(SEQ,1,clock|0x20u)) return 0;
    if(et4k) {
        result.stage="ET4K extension inventory/segmented mapping";
        if(!et_inventory()) return 0;
    }
    result.stage="BIOS layout";
    if(!layout_ok) return 0;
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
    if(et4k) {
        if(!et4k_capture_planes(&io,store.capacity,1,&store,workspace,
                                sizeof(workspace),&scratch,&latches)) return 0;
    } else if(!pal_vga_capture_planes(&io,&store,workspace,sizeof(workspace),
                                      &scratch,&latches)) return 0;
    memcpy(result.captured_latch,latches.bytes,4);
    if(!latches.valid || result.captured!=store.capacity ||
       memcmp(latches.bytes,result.expected_latch,4) || !map_matches(&map)) return 0;
    result.stage="capture physical oracle";
    if(!inspect(&map,result.after_capture,0)) return 0;
    result.capture_ok=1;
    result.stage="reference overwrite";
    if(!seed(1,&map)) return 0;
    result.stage="restore";
    if(et4k) {
        if(!et4k_restore_planes(&io,store.capacity,1,&store,workspace,
                                sizeof(workspace),scratch_addr,&latches)) return 0;
    } else if(!pal_vga_restore_planes(&io,&store,workspace,sizeof(workspace),
                                      scratch_addr,&latches)) return 0;
    if(!map_matches(&map)) return 0;
    result.stage="restore physical oracle";
    if(!inspect(&map,result.after_restore,0)) return 0;
    result.restore_ok=1;
    if(mode==0x12u && !et4k) {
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
    if(result.ext_valid) {
        unsigned i;
        fprintf(logfile,"ET4K CR32-37=");
        for(i=0;i<6u;++i) fprintf(logfile,"%s%02X",i?",":"",result.cr[i]);
        fprintf(logfile," SR06-07=%02X,%02X AC16=%02X bank=%02X\n",
                result.sr[0],result.sr[1],result.attr16,result.entry_bank);
    }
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
static int run_access(void)
{
    unsigned clock;
    set_mode(0x12u);
    if(mode_query(NULL,NULL)!=0x12u) {
        fprintf(logfile,"FAIL: access setup BIOS mode\n");
        return 0;
    }
    if(!supported_layout(0x12u)) {
        fprintf(logfile,"FAIL: access setup BIOS layout\n");
        return 0;
    }
    clock=reg_read(SEQ,1);
    if(!(inp(0x3cc)&2u) || (reg_read(SEQ,0)&3u)!=3u || clock>255u ||
       !reg_write(SEQ,1,clock|0x20u)) {
        fprintf(logfile,"FAIL: access setup blank\n");
        return 0;
    }
    return pal_vctx_access_test(&io.ports,et4k,store.capacity,logfile);
}
/* Two independent deterministic backing images: each capture must
 * match every byte of its own pattern in order; replay regenerates
 * those verified bytes. No DOS file I/O or large allocation during
 * ownership callbacks (1MiB exceeds conventional DOS memory). */
typedef struct ContextClient {
    RG_VideoContext slot;
    RG_VideoStore backing;
    PAL_VgaContextImage image;
    ET4K_ExtRegisters extra;
    PAL_VgaRegisterState baseline;
    RefMap map;
    unsigned variant,clock,bank,mode;
    rg_offset captured, address;
} ContextClient;
static ContextClient clients[2];
static RG_VideoOwner owner;
static PAL_VgaContextIo base_binding;
static ET4K_ContextIo et_binding;
static const PAL_VgaContextIo *binding;
static PAL_VgaAccessState live_access;
static PAL_VgaScratchShadow live_scratch;
static unsigned key_calls;
static int cross_enabled;
static const rg_u8 entry_rgb[2][3]={{11,27,43},{19,35,51}};
static const rg_u8 new_rgb[3]={7,49,23};

static int context_store_read(void *cookie,rg_offset off,rg_u8 *out,unsigned n)
{
    ContextClient *c=cookie;
    unsigned i,p;
    rg_offset addr;
    if(!n || off>=c->backing.capacity || (rg_offset)n>c->backing.capacity-off ||
       c->captured!=c->backing.capacity) return 0;
    p=(unsigned)(off/plane_size); addr=off%plane_size;
    for(i=0;i<n;++i) {
        out[i]=pattern(p,addr,c->variant);
        if(++addr==plane_size) { addr=0; ++p; }
    }
    return 1;
}
static int context_store_write(void *cookie,rg_offset off,const rg_u8 *in,unsigned n)
{
    ContextClient *c=cookie;
    unsigned i,p,want;
    rg_offset addr;
    if(!n || off!=c->captured || off>=c->backing.capacity ||
       (rg_offset)n>c->backing.capacity-off) return 0;
    p=(unsigned)(off/plane_size); addr=off%plane_size;
    for(i=0;i<n;++i,++off) {
        want=pattern(p,addr,c->variant);
        if(in[i]!=want) { mismatch(off,want,in[i]); return 0; }
        ++c->captured;
        if(++addr==plane_size) { addr=0; ++p; }
    }
    return 1;
}
static int context_key(void *cookie)
{
    unsigned port=(inp(0x3cc)&1u)?0x3d4u:0x3b4u;
    (void)cookie;
    if(!(reg_read(SEQ,1)&32u)) return 0;
    outp(0x3bf,3); outp(port+4u,0xa0);
    ++key_calls;
    /* Actual indexed inventory and bank readback occur inside adapter. */
    return 1;
}
static int all_revoked(void)
{
    return owner.phase==RG_VIDEO_SWITCHING &&
           !rg_video_can_physical(&clients[0].slot) &&
           !rg_video_can_physical(&clients[1].slot) &&
           !rg_video_can_virtual(&clients[0].slot) &&
           !rg_video_can_virtual(&clients[1].slot);
}
static int capture_image(ContextClient *c)
{
    unsigned p;
    c->captured=0;
    if(!pal_vga_context_capture(binding,&c->image,&live_access,&live_scratch,
                                workspace,sizeof(workspace)) ||
       c->captured!=c->backing.capacity || c->image.regs.seq[1]!=c->clock ||
       (et4k && (!c->extra.valid || c->extra.bank!=c->bank))) return 0;
    for(p=0;p<4u;++p)
        if(c->image.latches.bytes[p]!=pattern(p,SEED_ADDR,c->variant)) return 0;
    return 1;
}
static int context_quiesce(void *cookie,void *storage)
{
    (void)cookie; (void)storage;
    return all_revoked(); /* no asynchronous producer in test */
}
static int context_capture(void *cookie,void *storage)
{
    (void)cookie;
    result.stage="capture outgoing";
    return all_revoked() && capture_image(storage);
}
static int extension_equal(const ET4K_ExtRegisters *a,const ET4K_ExtRegisters *b)
{
    return a->valid && b->valid &&
           !memcmp(a->crtc32_37,b->crtc32_37,6u) &&
           !memcmp(a->seq6_7,b->seq6_7,2u) && a->attr16==b->attr16;
}
static void dump_context_ext(const ContextClient *c)
{
    unsigned i;
    fprintf(logfile,"Mode %02X CR32-37=",c->mode);
    for(i=0;i<6u;++i) fprintf(logfile,"%s%02X",i?",":"",(unsigned)c->extra.crtc32_37[i]);
    fprintf(logfile," SR06-07=%02X,%02X AC16=%02X bank=%02X\n",
            (unsigned)c->extra.seq6_7[0],(unsigned)c->extra.seq6_7[1],
            (unsigned)c->extra.attr16,(unsigned)c->extra.bank);
}
static int context_restore(void *cookie,const void *storage)
{
    const ContextClient *c=storage;
    ET4K_ExtRegisters current;
    (void)cookie;
    result.stage="restore incoming";
    if(!all_revoked()) return 0;
    /* Outgoing composite capture has left screen blank, AC/DAC
     * normalized and KEY established. Refuse incompatible current
     * configuration BEFORE any base timing writes in cross mode. */
    if(et4k && cross_enabled) {
        result.stage="cross extension preflight";
        if(!et4k_capture_extensions(&io.ports,&current,1) ||
           !extension_equal(&current,&c->extra)) return 0;
    }
    result.stage="restore incoming";
    if(!pal_vga_context_restore(binding,&c->image,&verification,&live_scratch,
                                workspace,sizeof(workspace))) return 0;
    live_access=c->image.access;
    return 1;
}
static const RG_VideoOps context_ops={context_quiesce,context_capture,context_restore,0};

static void tracked_out(unsigned port,rg_u8 value)
{
    outp(port,value);
    pal_vga_access_observe(&live_access,port,1,value);
}
static rg_u8 tracked_in(unsigned port)
{
    rg_u8 value=(rg_u8)inp(port);
    pal_vga_access_observe(&live_access,port,0,value);
    return value;
}
/* The oracle re-arms without changing memory except for its repaired
 * scratch; the final reference aperture read reloads known latches.
 * No independent read of actual latch scratch before capture. */
static int arm_prefix(ContextClient *c,int reload_latches)
{
    unsigned i,p,status=(inp(0x3cc)&1u)?0x3dau:0x3bau;
    rg_u8 known[4];
    if(reload_latches) {
        if(!map_enter(&c->map) || !reference_page(0) ||
           !reference_set(&c->map,4,0)) return 0;
        (void)raw_read(SEED_ADDR);
        if(!map_exit(&c->map)) return 0;
    }
    outp(0x3c8,255);
    for(i=0;i<3u;++i) outp(0x3c9,entry_rgb[c->variant][i]);
    (void)inp(status); outp(0x3c0,0x13); outp(0x3c0,2+c->variant);
    if(!pal_vga_register_capture(&io.ports,&c->baseline) ||
       !pal_vga_access_seed(&live_access,&c->baseline)) return 0;
    if(memcmp(c->baseline.dac[255],entry_rgb[c->variant],3u) ||
       c->baseline.attr[0x13]!=2+c->variant) return 0;
    (void)tracked_in(status);
    tracked_out(0x3c0,0x13); /* pending AC data on both */
    tracked_out(c->variant?0x3c7:0x3c8,255);
    if(c->variant) {
        if((tracked_in(0x3c9)&63u)!=entry_rgb[1][0] ||
           (tracked_in(0x3c9)&63u)!=entry_rgb[1][1]) return 0;
    } else tracked_out(0x3c9,new_rgb[0]);
    if(!reg_write(SEQ,1,c->clock)) return 0;
    pal_vga_scratch_reset(&live_scratch,c->address);
    for(p=0;p<4u;++p) known[p]=pattern(p,c->address,c->variant);
    pal_vga_scratch_observe(&live_scratch,c->address,15u,15u,known);
    return pal_vga_access_ready(&live_access);
}
static int prepare_context(ContextClient *c,unsigned variant)
{
    unsigned clock=reg_read(SEQ,1);
    if(clock>255u || !reg_write(SEQ,1,clock|32u)) return 0;
    c->variant=variant;
    c->clock=variant?clock|32u:clock&~32u;
    c->bank=et4k?(plane_size==4UL*N?(variant?0x23u:0x32u):
                 plane_size==2UL*N?(variant?0x01u:0x10u):0):0;
    c->address=variant?plane_size-1u:plane_size/2UL;
    c->backing.cookie=c; c->backing.capacity=4UL*plane_size;
    c->backing.read=context_store_read; c->backing.write=context_store_write;
    c->image.store=&c->backing; c->image.extra=et4k?&c->extra:NULL;
    if(et4k) {
        if(!et_inventory()) return 0;
        outp(0x3cd,c->bank);
        if((unsigned)inp(0x3cd)!=c->bank) return 0;
    }
    /* Distinct harmless registers/palette within each captured BIOS mode. */
    if(!reg_write(GC,8,variant?0x55u:0xaau) ||
       !map_save(&c->map) || !seed(variant,&c->map) ||
       !arm_prefix(c,0) || !capture_image(c)) return 0;
    return 1;
}
static int check_context(ContextClient *c)
{
    unsigned i,j;
    rg_u8 latch[4];
    if(!rg_video_can_physical(&c->slot) ||
       rg_video_can_physical(&clients[1u-c->variant].slot)) return 0;
    result.stage="restored clock/bank/scratch";
    if(reg_read(SEQ,1)!=c->clock || !map_matches(&c->map) ||
       live_scratch.address!=c->address || live_scratch.known!=15u) return 0;
    for(i=0;i<4u;++i)
        if(live_scratch.bytes[i]!=pattern(i,c->address,c->variant)) return 0;
    /* Only SEQ/indexed mapping and bank reads above. No AC status
     * or aperture access before actual guest continuation. */
    result.stage="guest continuation";
    if(!reg_write(SEQ,1,c->clock|32u)) return 0;
    if(c->variant) {
        if((tracked_in(0x3c9)&63u)!=entry_rgb[1][2]) return 0;
        for(i=0;i<3u;++i)
            if((tracked_in(0x3c9)&63u)!=c->baseline.dac[0][i]) return 0;
    } else {
        tracked_out(0x3c9,new_rgb[1]); tracked_out(0x3c9,new_rgb[2]);
    }
    tracked_out(0x3c0,5);
    result.stage="palette/AC oracle";
    if(!pal_vga_register_capture(&io.ports,&registers)) return 0;
    result.stage="base register oracle";
    if(registers.misc!=c->baseline.misc || registers.feature!=c->baseline.feature ||
       registers.seq_index!=c->baseline.seq_index ||
       registers.crtc_index!=c->baseline.crtc_index ||
       registers.gc_index!=c->baseline.gc_index ||
       memcmp(registers.seq,c->baseline.seq,sizeof(registers.seq)) ||
       memcmp(registers.crtc,c->baseline.crtc,sizeof(registers.crtc)) ||
       memcmp(registers.gc,c->baseline.gc,sizeof(registers.gc)) ||
       registers.pel_mask!=c->baseline.pel_mask) return 0;
    result.stage="palette/AC oracle";
    if(registers.attr_index!=0x13u) return 0;
    for(i=0;i<256u;++i)
        for(j=0;j<3u;++j) {
            unsigned want=(!c->variant && i==255u)?new_rgb[j]:c->baseline.dac[i][j];
            if(registers.dac[i][j]!=want) return 0;
        }
    for(i=0;i<21u;++i)
        if(registers.attr[i]!=(i==0x13u?5u:c->baseline.attr[i])) return 0;
    result.stage="physical plane/latch oracle";
    for(i=0;i<4u;++i) result.expected_latch[i]=pattern(i,SEED_ADDR,c->variant);
    if(!inspect(&c->map,latch,c->variant)) return 0;
    return 1;
}
/* Admit only BIOS-created standard modes; never replay arbitrary
 * timings or call BIOS while the owner manager is active. */
static int context_mode(unsigned mode)
{
    unsigned clock;
    set_mode(mode);
    if(mode_query(NULL,NULL)!=mode || !supported_layout(mode)) return 0;
    clock=reg_read(SEQ,1);
    return (inp(0x3cc)&2u) && (reg_read(SEQ,0)&3u)==3u &&
           clock<=255u && reg_write(SEQ,1,clock|32u);
}
static int run_context(int cross)
{
    unsigned step,which;
    RG_VideoResult rc;
    static const unsigned order[4]={0,1,0,1};
    memset(&result,0,sizeof(result));
    cross_enabled=cross;
    clients[0].mode=cross?3u:0x12u;
    clients[1].mode=cross?0x13u:0x12u;
    result.stage="BIOS mode/layout";
    if(!context_mode(clients[0].mode)) goto fail;
    result.stage="adapter";
    if(et4k) {
        if(!et4k_context_init(&et_binding,&io,store.capacity,NULL,context_key)) goto fail;
        binding=&et_binding.base;
    } else {
        base_binding.io=&io; base_binding.capacity=store.capacity; binding=&base_binding;
    }
    result.stage="prepare A";
    if(!prepare_context(&clients[0],0)) goto fail;
    result.stage="prepare B BIOS mode/layout";
    if(cross && !context_mode(clients[1].mode)) goto fail;
    result.stage="prepare B";
    if(!prepare_context(&clients[1],1)) goto fail;
    if(cross && et4k) {
        dump_context_ext(&clients[0]); dump_context_ext(&clients[1]);
        result.stage="cross extension eligibility";
        if(!extension_equal(&clients[0].extra,&clients[1].extra)) goto fail;
        fprintf(logfile,"Cross extension inventory match (03/13); bank selectors may differ\n");
    }
    result.stage="owner initialization";
    if(rg_video_owner_init(&owner,&context_ops,NULL)!=RG_VIDEO_OK) goto fail;
    for(which=0;which<2u;++which)
        if(rg_video_attach(&owner,&clients[which].slot,&clients[which])!=RG_VIDEO_OK ||
           rg_video_set_saved(&clients[which].slot,1)!=RG_VIDEO_OK) goto fail;
    for(step=0;step<4u;++step) {
        which=order[step];
        fprintf(logfile,"Starting context switch %u owner=%c bank=%02X scratch=%lu\n",
                step+1u,'A'+which,clients[which].bank,clients[which].address);
        if(fflush(logfile)!=0) goto fail;
        /* Logging occurs only with normalized phases, before re-arming
         * the outgoing client. No DOS call inside the live prefix. */
        result.stage="re-arm outgoing";
        if(step && !arm_prefix(&clients[order[step-1u]],1)) goto fail;
        result.stage="ownership switch";
        rc=rg_video_switch(&owner,&clients[which].slot);
        if(rc!=RG_VIDEO_OK) {
            fprintf(logfile,"Owner result=%u phase=%u physical A=%u B=%u\n",
                    (unsigned)rc,(unsigned)owner.phase,
                    (unsigned)rg_video_can_physical(&clients[0].slot),
                    (unsigned)rg_video_can_physical(&clients[1].slot));
            goto fail;
        }
        if(!check_context(&clients[which])) goto fail;
        if(cross) fprintf(logfile,"Verified physical BIOS image mode=%02X SR04=%02X GC05=%02X GC06=%02X\n",
                          clients[which].mode,(unsigned)registers.seq[4],
                          (unsigned)registers.gc[5],(unsigned)registers.gc[6]);
        fprintf(logfile,"PASS: context switch %u owner=%c bytes=%lu clock=%02X bank=%02X\n",
                step+1u,'A'+which,clients[which].captured,clients[which].clock,clients[which].bank);
    }
    result.stage="re-arm final";
    if(!arm_prefix(&clients[order[3]],1)) goto fail;
    result.stage="release";
    if(rg_video_switch(&owner,NULL)!=RG_VIDEO_OK || owner.phase!=RG_VIDEO_IDLE ||
       !rg_video_can_virtual(&clients[0].slot) || !rg_video_can_virtual(&clients[1].slot)) goto fail;
    fprintf(logfile,"Context switches passed=4/4; release=PASS; KEY calls=%u\n",key_calls);
    if(cross) fprintf(logfile,"Cross-mode 03/13 register and memory replay=PASS\n");
    return 1;
fail:
    if(result.mismatch_valid)
        fprintf(logfile,"Mismatch plane-major offset=%lu expected=%02X actual=%02X\n",
                result.mismatch,result.want,result.got);
    fprintf(logfile,"FAIL: context phase=%s\n",result.stage);
    return 0;
}


/* Physical qualification of the independent v0213 memory model.
 * All operations on controlled mode-12 source/destination bytes,
 * then a BIOS-established mode-03/13 address mapping observation.
 * No arbitrary timing or chipset extension writes. */
#ifdef PAL_VCTX_HOST_MOCK
extern rg_u8 mock_vctx_guest_read(unsigned,unsigned);
extern void mock_vctx_guest_write(unsigned,unsigned,rg_u8);
#endif
static rg_u8 cpu_read(unsigned seg,unsigned off)
{
#ifdef PAL_VCTX_HOST_MOCK
    return mock_vctx_guest_read(seg,off);
#else
    const volatile rg_u8 __far *p=(const volatile rg_u8 __far *)MK_FP(seg,off);
    return *p;
#endif
}
static void cpu_write(unsigned seg,unsigned off,rg_u8 value)
{
#ifdef PAL_VCTX_HOST_MOCK
    mock_vctx_guest_write(seg,off,value);
#else
    volatile rg_u8 __far *p=(volatile rg_u8 __far *)MK_FP(seg,off);
    *p=value;
#endif
}

#define MEM_SRC 0x137bu
#define MEM_DST 0x2a6du
#define MEM_DUMP 0x3b91u
static const rg_u8 mem_source[4]={0x9a,0x3c,0xf0,0x67};
static const rg_u8 mem_dest[4]={0x21,0x46,0x8b,0xd2};
static PAL_VgaRegisterState mem_regs;
static ET4K_ExtRegisters mem_ext;

static int mem_bank(unsigned read,unsigned write)
{
    unsigned value=(read<<4)|write;
    if(!et4k) return !value;
    outp(0x3cd,value);
    return (unsigned)inp(0x3cd)==value;
}
static int mem_decode(unsigned off,int writing,PAL_VgaMemAddress *a)
{
    if(et4k) return et4k_memory_sequential(&mem_regs,&mem_ext,store.capacity,
                                           0xa0000UL+off,writing,a);
    return pal_vga_memory_sequential(&mem_regs,store.capacity,0xa0000UL+off,0,a);
}
/* Register writes are independently checked; the model consumes a
 * known register image, not values inferred from test results. */
static int mem_gc(unsigned index,unsigned value)
{
    static const unsigned mask[9]={15,15,15,31,3,11,15,15,255};
    value=(mem_regs.gc[index]&~mask[index])|value;
    if(!reg_write(GC,index,value)) return 0;
    mem_regs.gc[index]=(rg_u8)value;
    return 1;
}
static int mem_mask(unsigned value)
{
    value=(mem_regs.seq[2]&~15u)|value;
    if(!reg_write(SEQ,2,value)) return 0;
    mem_regs.seq[2]=(rg_u8)value;
    return 1;
}
static int mem_set_bits(unsigned port,unsigned index,unsigned mask,unsigned value)
{
    unsigned old=reg_read(port,index);
    return old<=255u && reg_write(port,index,(old&~mask)|value);
}
static int mem_seed(const RefMap *m,unsigned read_page,unsigned write_page)
{
    unsigned p;
    if(!map_enter(m) || !mem_set_bits(GC,0,15,0) || !mem_set_bits(GC,7,15,15)) return 0;
    for(p=0;p<4u;++p) {
        if(!reference_set(m,0,1u<<p) || !reference_page(read_page)) return 0;
        raw_write(MEM_SRC,mem_source[p]);
        if(!reference_page(write_page)) return 0;
        raw_write(MEM_DST,mem_dest[p]);
        raw_write(MEM_DUMP,0);
    }
    return mem_bank(read_page,write_page) &&
           pal_vga_register_capture(&io.ports,&mem_regs) &&
           (!et4k || et4k_capture_extensions(&io.ports,&mem_ext,1));
}
static int mem_expect(const char *kind,unsigned index,unsigned want,unsigned got)
{
    if(want==got) return 1;
    fprintf(logfile,"Mismatch %s index=%u expected=%02X actual=%02X\n",kind,index,want,got);
    return 0;
}
static int mem_write_case(const RefMap *m,unsigned read_page,unsigned write_page,
                          unsigned mode,unsigned op,unsigned variant)
{
    static const unsigned hosts[5]={0x81,0x56,0xff,0x00,0xff};
    static const unsigned masks2[5]={0x5a,0xff,0x00,0x81,0xff};
    static const unsigned planes2[5]={15,5,10,0,15};
    static const unsigned rotations[5]={0,1,4,7,3};
    PAL_VgaLatchImage latches;
    PAL_VgaMemAddress a,src;
    PAL_VgaWriteEffect effect;
    PAL_VgaScratchShadow scratch;
    unsigned p,host=hosts[variant], mask=masks2[variant], planes=planes2[variant];
    rg_u8 got;
    if(!mem_seed(m,read_page,write_page)) return 0;
    if(!mem_gc(0,variant==4u?5u:9u^variant) || !mem_gc(1,6u^variant) ||
       !mem_gc(3,op*8u+rotations[variant]) || !mem_gc(5,mode) ||
       !mem_gc(8,mask) || !mem_mask(planes) ||
       !mem_decode(MEM_SRC,0,&src) || !mem_decode(MEM_DST,1,&a) ||
       src.address!=read_page*N+MEM_SRC || a.address!=write_page*N+MEM_DST) return 0;
    memcpy(latches.bytes,mem_source,4u); latches.valid=1;
    if(!pal_vga_memory_effect(&mem_regs,&a,&latches,(rg_u8)host,&effect) ||
       effect.affected!=planes || effect.known!=planes) return 0;
    pal_vga_scratch_reset(&scratch,a.address);
    pal_vga_scratch_observe(&scratch,a.address,15u,15u,mem_dest);
    /* Exactly one real source read loads all four latches. No
     * intermediary aperture access before the real destination write. */
    got=cpu_read(0xa000u,MEM_SRC);
    if(!mem_expect("source",src.read_plane,mem_source[src.read_plane],got)) return 0;
    cpu_write(0xa000u,MEM_DST,(rg_u8)host);
    if(!pal_vga_memory_observe_write(&scratch,&mem_regs,&a,&latches,(rg_u8)host) ||
       scratch.known!=15u) return 0;
    /* Independently dump the physical post-write latches before
     * any reads, then examine both destination and source planes. */
    if(!map_enter(m) || !reference_set(m,0,15u) || !reference_set(m,5,1u))
        return 0;
    raw_write(MEM_DUMP,0);
    if(!reference_set(m,5,0) || !reference_page(write_page)) return 0;
    for(p=0;p<4u;++p) {
        if(!reference_set(m,4,p) ||
           !mem_expect("post-write latch",p,mem_source[p],raw_read(MEM_DUMP)) ||
           !mem_expect("destination",p,scratch.bytes[p],raw_read(MEM_DST))) return 0;
    }
    if(!reference_page(read_page)) return 0;
    for(p=0;p<4u;++p)
        if(!reference_set(m,4,p) ||
           !mem_expect("source preserved",p,mem_source[p],raw_read(MEM_SRC))) return 0;
    return 1;
}
static int mem_read_cases(const RefMap *m,unsigned read_page,unsigned write_page)
{
    PAL_VgaMemAddress a;
    PAL_VgaLatchImage l;
    rg_u8 value;
    unsigned cmp,care,p;
    if(!mem_seed(m,read_page,write_page)) return 0;
    memcpy(l.bytes,mem_source,4u); l.valid=1;
    for(p=0;p<4u;++p) {
        if(!mem_gc(4,p) || !mem_decode(MEM_SRC,0,&a) ||
           !pal_vga_memory_read_value(&mem_regs,&a,&l,&value) ||
           !mem_expect("read map",p,value,cpu_read(0xa000u,MEM_SRC))) return 0;
    }
    if(!mem_gc(5,8)) return 0;
    for(cmp=0;cmp<16u;++cmp) for(care=0;care<16u;++care) {
        if(!mem_gc(2,cmp) || !mem_gc(7,care) || !mem_decode(MEM_SRC,0,&a) ||
           !pal_vga_memory_read_value(&mem_regs,&a,&l,&value) ||
           !mem_expect("color comparison",cmp*16u+care,value,cpu_read(0xa000u,MEM_SRC)))
            return 0;
    }
    /* Read mode 1 must load the same physical latches as read mode 0. */
    if(!map_enter(m) || !reference_set(m,0,15u) ||
       !reference_set(m,5,1u)) return 0;
    raw_write(MEM_DUMP,0);
    if(!reference_set(m,5,0) || !reference_page(write_page)) return 0;
    for(p=0;p<4u;++p)
        if(!reference_set(m,4,p) ||
           !mem_expect("post-read latch",p,mem_source[p],raw_read(MEM_DUMP)))
            return 0;
    return 1;
}

/* Characterize canonical addresses empirically; do not assume the
 * same chain4/odd-even address interpretation on all chips. Scan
 * complete plane windows after marker writes in BIOS-native mapping.
 * Test only ordinary byte accesses, mode 0, all bits enabled. */
static int mem_mapping(unsigned mode)
{
    RefMap m;
    unsigned p,i,seg,off,page,found=0;
    unsigned marker_plane[4];
    rg_offset marker_address[4],k;
    rg_u8 dumped[4],expected[4];
    const char *kind=mode==3u?"odd-even":"chain4";
    seg=mode==3u?0xb800u:0xa000u;
    off=mode==3u?0x660u:0x1234u;
    fprintf(logfile,"Starting address mapping %s mode=%02X\n",kind,mode);
    if(fflush(logfile)!=0 || !context_mode(mode) || (et4k && !et_inventory()) ||
       !map_save(&m)) return 0;
    fprintf(logfile,"%s BIOS SR02=%02X SR04=%02X GC05=%02X GC06=%02X\n",
            kind,m.old[0],m.old[1],m.old[5],m.old[6]);
    if(fflush(logfile)!=0 || !map_enter(&m)) return 0;
    /* Clear all installed plane bytes; avoid assumptions about aliases. */
    for(p=0;p<4u;++p) {
        if(!reference_set(&m,0,1u<<p)) return 0;
        for(page=0;(rg_offset)page*N<plane_size;++page) {
            if(!reference_page(page)) return 0;
            for(k=0;k<N;++k) raw_write((unsigned)k,0);
        }
    }
    if(!map_exit(&m) || !mem_bank(0,0) || !mem_set_bits(SEQ,2,15,mode==3u?3u:15u) ||
       !mem_set_bits(GC,0,15,0) || !mem_set_bits(GC,1,15,0) || !mem_set_bits(GC,3,31,0) ||
       !reg_write(GC,5,m.old[5]&~0x0bu) || !reg_write(GC,8,255u)) return 0;
    for(i=0;i<4u;++i) cpu_write(seg,off+i,(rg_u8)(0x91u+i));
    for(i=0;i<4u;++i)
        if(!mem_expect(kind,i,0x91u+i,cpu_read(seg,off+i))) return 0;
    if(!map_enter(&m) || !reference_page(0) ||
       !reference_set(&m,0,15u) || !reference_set(&m,5,1u)) return 0;
    raw_write(MEM_DUMP,0);
    if(!reference_set(&m,5,0)) return 0;
    for(p=0;p<4u;++p) {
        if(!reference_set(&m,4,p)) return 0;
        dumped[p]=raw_read(MEM_DUMP);
    }
    /* MEM_DUMP is a dedicated independent oracle location, not
     * one of the ordinary candidates. Restore all zero afterwards. */
    if(!reference_set(&m,0,15u)) return 0;
    raw_write(MEM_DUMP,0);
    for(p=0;p<4u;++p) {
        if(!reference_set(&m,4,p)) return 0;
        for(page=0;(rg_offset)page*N<plane_size;++page) {
            if(!reference_page(page)) return 0;
            for(k=0;k<N;++k) {
                unsigned v=raw_read((unsigned)k);
                if(v) {
                    if(v<0x91u || v>0x94u || (found&(1u<<(v-0x91u)))) {
                        fprintf(logfile,"Unexpected %s byte plane=%u address=%lu value=%02X\n",
                                kind,p,page*N+k,v);
                        return 0;
                    }
                    i=v-0x91u; found|=1u<<i;
                    marker_plane[i]=p; marker_address[i]=page*N+k;
                }
            }
        }
    }
    if(found!=15u) return 0;
    memset(expected,0,sizeof(expected));
    for(i=0;i<4u;++i) {
        fprintf(logfile,"%s CPU=%04X:%04X marker=%02X plane=%u address=%lu\n",
                kind,seg,off+i,0x91u+i,marker_plane[i],marker_address[i]);
        if(marker_address[i]==marker_address[3]) expected[marker_plane[i]]=(rg_u8)(0x91u+i);
    }
    fprintf(logfile,"%s final read latches=%02X,%02X,%02X,%02X same-row=%s\n",
            kind,(unsigned)dumped[0],(unsigned)dumped[1],(unsigned)dumped[2],
            (unsigned)dumped[3],memcmp(dumped,expected,4u)?"DIFFERENT":"MATCH");
    /* Report placement rather than force an address formula. Restore
     * BIOS text via common recovery, not via the reference map. */
    return 1;
}
static int mem_setup(RefMap *map)
{
    return context_mode(0x12u) && (!et4k || et_inventory()) && map_save(map);
}
static int mem_write_cases(const RefMap *map,unsigned read_page,unsigned write_page,
                           unsigned *passed)
{
    unsigned mode,op,variant,variants;
    for(mode=0;mode<4u;++mode) {
        variants=mode==3u?5u:4u;
        for(op=0;op<4u;++op) for(variant=0;variant<variants;++variant) {
            if(!mem_write_case(map,read_page,write_page,mode,op,variant)) {
                fprintf(logfile,"Write case mode=%u logic=%u variant=%u\n",mode,op,variant);
                return 0;
            }
            ++*passed;
        }
        fprintf(logfile,"PASS: write mode %u (%u cases)\n",mode,4u*variants);
        if(fflush(logfile)!=0) return 0;
    }
    return 1;
}
static int run_memory(void)
{
    RefMap map;
    unsigned passed=0,mapping=0;
    int writes,reads;
    unsigned read_page=(unsigned)(plane_size/N)-1u,write_page=0;
    if(!mem_setup(&map)) {
        fprintf(logfile,"FAIL: memory phase=BIOS mode/layout\n");
        return 0;
    }
    fprintf(logfile,"Memory pipeline source page=%u destination page=%u\n",read_page,write_page);
    writes=mem_write_cases(&map,read_page,write_page,&passed);
    if(!writes)
        fprintf(logfile,"FAIL: memory phase=write pipeline\n");
    /* Independent phases restart from checked BIOS layouts, so a
     * datapath mismatch cannot suppress the address observations.
     * A failed initial adapter/layout check still refuses all work. */
    if(fflush(logfile)!=0) return 0;
    reads=mem_setup(&map) && mem_read_cases(&map,read_page,write_page);
    if(reads) {
        fprintf(logfile,"PASS: read modes 0/1 (260 cases)\n");
        fprintf(logfile,"Memory write cases=%u/68 read cases=260/260\n",passed);
    } else {
        fprintf(logfile,"FAIL: memory phase=read pipeline\n");
        fprintf(logfile,"Memory write cases=%u/68 read cases=FAIL\n",passed);
    }
    if(fflush(logfile)!=0) return 0;
    if(mem_mapping(3u)) ++mapping;
    else fprintf(logfile,"FAIL: memory phase=odd-even mapping\n");
    if(fflush(logfile)!=0) return 0;
    if(mem_mapping(0x13u)) ++mapping;
    else fprintf(logfile,"FAIL: memory phase=chain4 mapping\n");
    fprintf(logfile,"Address mapping observations=%u/2\n",mapping);
    return writes && passed==68u && reads && mapping==2u;
}

/* Address provenance qualification. Every canonical row has a unique
 * four-plane tag, including bank number. A previously loaded tagged
 * row and a guest read can therefore be distinguished even when the
 * guest return value is sourced elsewhere or bypasses the latches.
 * Tags never assume a CPU address organization. */
static rg_u8 addr_tag(unsigned plane,rg_offset row)
{
    rg_u8 lo=(rg_u8)row,mid=(rg_u8)(row>>8),hi=(rg_u8)(row>>16);
    /* Invertible modulo-256 transform: every plane varies with
     * both low and high address bytes, not one constant bank byte. */
    if(plane==0u) return (rg_u8)((rg_u8)(lo+mid)^0xa5u);
    if(plane==1u) return (rg_u8)((rg_u8)(lo+2u*mid+hi)^0x5au);
    if(plane==2u) return (rg_u8)((rg_u8)(lo+mid+hi)^0xc0u);
    return (rg_u8)(lo^mid^hi^0x3cu);
}
static int addr_tag_row(const rg_u8 bytes[4],rg_offset *row)
{
    unsigned p;
    unsigned x=bytes[0]^0xa5u,y=bytes[1]^0x5au,z=bytes[2]^0xc0u;
    rg_u8 hi=(rg_u8)(z-x),mid=(rg_u8)(y-z),lo=(rg_u8)(x-mid);
    rg_offset a=(rg_offset)lo|((rg_offset)mid<<8)|((rg_offset)hi<<16);
    if(a>=plane_size) return 0;
    for(p=0;p<4u;++p) if(bytes[p]!=addr_tag(p,a)) return 0;
    *row=a;
    return 1;
}
static int addr_fill(const RefMap *m,int verify)
{
    unsigned p,page;
    rg_offset k,row;
    if(!map_enter(m)) return 0;
    for(p=0;p<4u;++p) {
        if(!reference_set(m,verify?4u:0u,verify?p:1u<<p)) return 0;
        for(page=0;(rg_offset)page*N<plane_size;++page) {
            if(!reference_page(page)) return 0;
            for(k=0;k<N;++k) {
                row=(rg_offset)page*N+k;
                if(verify) {
                    if(raw_read((unsigned)k)!=addr_tag(p,row)) {
                        fprintf(logfile,"Unexpected tag plane=%u row=%lu\n",p,row);
                        return 0;
                    }
                } else raw_write((unsigned)k,addr_tag(p,row));
            }
        }
    }
    return 1;
}
static int addr_restore_row(const RefMap *m,rg_offset row)
{
    unsigned p,off=(unsigned)(row%N);
    if(!reference_page((unsigned)(row/N))) return 0;
    for(p=0;p<4u;++p) {
        if(!reference_set(m,0,1u<<p)) return 0;
        raw_write(off,addr_tag(p,row));
    }
    return 1;
}
static int addr_guest_map(const RefMap *m,unsigned mask,unsigned read_map)
{
    return map_exit(m) && mem_bank(0,0) &&
           mem_set_bits(SEQ,2,15,mask) && mem_set_bits(GC,4,3,read_map) &&
           mem_set_bits(GC,0,15,0) && mem_set_bits(GC,1,15,0) &&
           mem_set_bits(GC,3,31,0) && mem_set_bits(GC,5,11,0) &&
           reg_write(GC,8,255u);
}
static int addr_latch_probe(const RefMap *m,unsigned seg,unsigned off,
                            unsigned mask,unsigned read_map,rg_offset prior,
                            const PAL_VgaMemLocation *loc,int *location_ok,int do_read)
{
    rg_u8 bytes[4],got=0;
    rg_offset row;
    unsigned p;
    if(!map_enter(m) || !reference_page(0) || !reference_set(m,4,0) ||
       raw_read((unsigned)prior)!=addr_tag(0,prior) ||
       !addr_guest_map(m,mask,read_map)) return 0;
    if(do_read) got=cpu_read(seg,off);
    if(!map_enter(m) || !reference_page(0) ||
       !reference_set(m,0,15) || !reference_set(m,5,1)) return 0;
    raw_write(MEM_DUMP,0);
    if(!reference_set(m,5,0)) return 0;
    for(p=0;p<4u;++p) {
        if(!reference_set(m,4,p)) return 0;
        bytes[p]=raw_read(MEM_DUMP);
    }
    if(!do_read) {
        int ok=addr_tag_row(bytes,&row) && row==prior;
        fprintf(logfile,"Latch transition control prior=%lu %s\n",prior,ok?"PASS":"FAIL");
        return ok && addr_restore_row(m,MEM_DUMP);
    }
    fprintf(logfile,"  prior=%lu read=%02X expected=%02X latches=%02X,%02X,%02X,%02X ",
            prior,(unsigned)got,(unsigned)addr_tag(loc->read_plane,loc->row),
            (unsigned)bytes[0],(unsigned)bytes[1],(unsigned)bytes[2],(unsigned)bytes[3]);
    if(addr_tag_row(bytes,&row))
        fprintf(logfile,"row=%lu %s\n",row,row==prior?"PRIOR":row==loc->row?"SAME":"OTHER");
    else fprintf(logfile,"row=UNKNOWN\n");
    if(got!=addr_tag(loc->read_plane,loc->row)) *location_ok=0;
    return addr_restore_row(m,MEM_DUMP);
}
static int addr_write_probe(const RefMap *m,unsigned seg,unsigned off,
                            unsigned mask,unsigned read_map,const PAL_VgaMemLocation *loc,
                            int *location_ok)
{
    unsigned p,marker=0,selected=mask&loc->write_candidates;
    /* A byte distinct from every expected plane in this row. */
    for(p=0;p<4u;) {
        if(marker==addr_tag(p,loc->row)) { ++marker; p=0; }
        else ++p;
    }
    if(!addr_guest_map(m,mask,read_map)) return 0;
    cpu_write(seg,off,(rg_u8)marker);
    if(!map_enter(m) || !reference_page(0)) return 0;
    for(p=0;p<4u;++p) {
        unsigned want=(selected&(1u<<p))?marker:addr_tag(p,loc->row),got;
        if(!reference_set(m,4,p)) return 0;
        got=raw_read((unsigned)loc->row);
        if(want!=got) {
            fprintf(logfile,"  WRITE mismatch plane=%u expected=%02X actual=%02X\n",p,want,got);
            *location_ok=0;
        }
    }
    return addr_restore_row(m,loc->row);
}
static int addr_mode(unsigned mode)
{
    static const unsigned text_offsets[]={0,1,2,3,0x660,0x661,0x662,0x663,
                                          0x7ffc,0x7ffd,0x7ffe,0x7fff};
    static const unsigned chain_offsets[]={0,1,2,3,0x1234,0x1235,0x1236,0x1237,
                                           0xfffc,0xfffd,0xfffe,0xffff};
    static const rg_offset prior[2]={0x4c82UL,0xa9d3UL};
    RefMap m;
    PAL_VgaLocationLayout layout;
    PAL_VgaMemLocation loc;
    unsigned seg,i,j,off,mask,read_map,n=mode==3u?16u:12u,passed=0;
    int location_ok;
    const char *kind=mode==3u?"odd-even":"chain4";
    layout=mode==3u?PAL_VGA_LOCATION_ODD_ALIGNED:
                     et4k?PAL_VGA_LOCATION_CHAIN_PACKED:PAL_VGA_LOCATION_CHAIN_ALIGNED;
    seg=mode==3u?0xb800u:0xa000u;
    fprintf(logfile,"Starting address provenance %s profile=%s\n",kind,
            layout==PAL_VGA_LOCATION_CHAIN_PACKED?"packed":"aligned");
    if(fflush(logfile)!=0 || !context_mode(mode) || (et4k && !et_inventory()) ||
       !map_save(&m) || !mem_bank(0,0) ||
       !pal_vga_register_capture(&io.ports,&mem_regs) || !addr_fill(&m,0)) return 0;
    /* Exactly the same register transitions and dump, no guest read.
     * If switching mapping itself disrupts latches, don't interpret
     * the subsequent read trace as proof of CPU latch behavior. */
    for(j=0;j<2u;++j) {
        if(!addr_latch_probe(&m,seg,0,mode==3u?3u:15u,0,prior[j],NULL,NULL,0))
            return 0;
        if(mode==3u && !addr_latch_probe(&m,seg,0,15u,2u,prior[j],NULL,NULL,0))
            return 0;
    }
    for(i=0;i<n;++i) {
        off=mode==3u?text_offsets[i<12u?i:i-8u]:chain_offsets[i];
        /* Additional text samples exercise upper GC04 plane pair and
         * all four map enables, beyond BIOS's usual planes 0/1. */
        read_map=i>=12u?2u:0u;
        mask=mode==3u && i<12u?3u:15u;
        mem_regs.gc[4]=(rg_u8)read_map;
        if(!pal_vga_memory_location(&mem_regs,store.capacity,
                   (rg_offset)seg*16UL+off,layout,&loc)) return 0;
        fprintf(logfile,"%s CPU=%04X:%04X map=%X mask=%X predicted row=%lu plane=%u candidates=%X\n",
                kind,seg,off,read_map,mask,loc.row,loc.read_plane,loc.write_candidates);
        location_ok=1;
        for(j=0;j<2u;++j)
            if(!addr_latch_probe(&m,seg,off,mask,read_map,prior[j],&loc,&location_ok,1))
                return 0;
        if(!addr_write_probe(&m,seg,off,mask,read_map,&loc,&location_ok)) return 0;
        if(location_ok) ++passed;
        if(fflush(logfile)!=0) return 0;
    }
    /* Whole-store independent check catches unintended aliases after
     * restoring the intended row after each write. */
    location_ok=addr_fill(&m,1);
    fprintf(logfile,"%s location cases=%u/%u complete tags=%s\n",
            kind,passed,n,location_ok?"PASS":"FAIL");
    return passed==n && location_ok;
}
static int run_address(void)
{
    unsigned passed=0;
    if(addr_mode(3u)) ++passed;
    else fprintf(logfile,"FAIL: address odd-even\n");
    if(fflush(logfile)!=0) return 0;
    if(addr_mode(0x13u)) ++passed;
    else fprintf(logfile,"FAIL: address chain4\n");
    fprintf(logfile,"Address provenance suites=%u/2\n",passed);
    return passed==2u;
}

/* Bounded post-write latch observation in BIOS odd/even and chain4.
 * Seed only independently located prior/target rows; dump latches
 * using raw mode-1 write BEFORE any physical VRAM read. Controls
 * perform identical map transitions with no guest CPU write. */
static int qual_latch_mode(unsigned mode)
{
    RefMap map;
    PAL_VgaMemLocation loc;
    PAL_VgaLocationLayout layout=mode==3u?PAL_VGA_LOCATION_ODD_ALIGNED:
          et4k?PAL_VGA_LOCATION_CHAIN_PACKED:PAL_VGA_LOCATION_CHAIN_ALIGNED;
    unsigned seg=mode==3u?0xb800u:0xa000u;
    unsigned i,j,p,off,mask,retained=0,completed=0;
    rg_offset prior,row;
    rg_u8 got[4],want[4],marker;
    if(!context_mode(mode) || (et4k && !et_inventory()) ||
       !map_save(&map) || !mem_bank(0,0) ||
       !pal_vga_register_capture(&io.ports,&mem_regs)) return 0;
    for(i=0;i<2u;++i) {
        off=mode==3u?0x660u+i:0x1234u+3u*i;
        mask=mode==3u?3u:15u;
        if(!pal_vga_memory_location(&mem_regs,store.capacity,
                      (rg_offset)seg*16UL+off,layout,&loc)) return 0;
        for(j=0;j<2u;++j) {
            prior=j?0xa9d3UL:0x4c82UL;
            if(!map_enter(&map) || !addr_restore_row(&map,prior) ||
               !addr_restore_row(&map,loc.row) ||
               !addr_latch_probe(&map,seg,off,mask,0,prior,NULL,NULL,0)) return 0;
            /* Distinct marker for each destination plane. */
            marker=0;
            for(p=0;p<4u;) {
                if(marker==addr_tag(p,loc.row)) { ++marker; p=0; }
                else ++p;
            }
            if(!map_enter(&map) || !reference_page(0) ||
               !reference_set(&map,4,0) ||
               raw_read((unsigned)prior)!=addr_tag(0,prior) ||
               !addr_guest_map(&map,mask,0)) return 0;
            cpu_write(seg,off,marker);
            if(!map_enter(&map) || !reference_page(0) ||
               !reference_set(&map,0,15u) || !reference_set(&map,5,1u)) return 0;
            raw_write(MEM_DUMP,0);
            if(!reference_set(&map,5,0)) return 0;
            for(p=0;p<4u;++p) {
                if(!reference_set(&map,4,p)) return 0;
                got[p]=raw_read(MEM_DUMP);
                want[p]=addr_tag(p,prior);
            }
            fprintf(logfile,"WRITE-LATCH mode=%02X CPU=%04X:%04X prior=%lu observed=%02X,%02X,%02X,%02X ",
                    mode,seg,off,prior,(unsigned)got[0],(unsigned)got[1],(unsigned)got[2],(unsigned)got[3]);
            if(addr_tag_row(got,&row)) fprintf(logfile,"row=%lu ",row);
            else fprintf(logfile,"row=UNKNOWN ");
            fprintf(logfile,"retained=%s\n",!memcmp(got,want,4u)?"YES":"NO");
            retained+=!memcmp(got,want,4u);
            for(p=0;p<4u;++p) {
                unsigned expected=(mask&loc.write_candidates&(1u<<p))?marker:addr_tag(p,loc.row);
                if(!reference_set(&map,4,p) ||
                   !mem_expect("qualified destination",p,expected,raw_read((unsigned)loc.row))) return 0;
            }
            if(!addr_restore_row(&map,loc.row)) return 0;
            ++completed;
        }
    }
    fprintf(logfile,"WRITE-LATCH mode=%02X completed=%u/4 retained=%u/4\n",mode,completed,retained);
    return completed==4u;
}
static int qual_setup(void)
{
    return context_mode(0x12u) && (!et4k || et_inventory());
}
static int run_qual(void)
{
    unsigned completed=0,expected=et4k?6u:5u;
    if(!qual_setup()) {
        fprintf(logfile,"FAIL: QUAL initial BIOS mode/layout\n");
        return 0;
    }
    fprintf(logfile,"QUAL observations, not an assertion of universal hardware semantics\n");
    if(pal_vctx_qual_dac(&io.ports,logfile)) ++completed;
    else fprintf(logfile,"FAIL: QUAL DAC controls\n");
    if(fflush(logfile)!=0) return 0;
    if(qual_setup() && pal_vctx_qual_masks(&io.ports,logfile)) ++completed;
    else fprintf(logfile,"FAIL: QUAL mask controls\n");
    if(fflush(logfile)!=0) return 0;
    if(qual_setup() && pal_vctx_qual_status(&io.ports,logfile)) ++completed;
    else fprintf(logfile,"FAIL: QUAL status controls\n");
    if(fflush(logfile)!=0) return 0;
    if(qual_latch_mode(3u)) ++completed;
    else fprintf(logfile,"FAIL: QUAL odd-even write latch\n");
    if(fflush(logfile)!=0) return 0;
    if(qual_latch_mode(0x13u)) ++completed;
    else fprintf(logfile,"FAIL: QUAL chain4 write latch\n");
    if(fflush(logfile)!=0) return 0;
    if(et4k) {
        if(qual_setup() && pal_vctx_qual_key(&io.ports,store.capacity,logfile)) ++completed;
        else fprintf(logfile,"FAIL: QUAL KEY controls\n");
    }
    fprintf(logfile,"QUAL completed sections=%u/%u\n",completed,expected);
    return completed==expected;
}

/* Destructive, disposable DOS fixture: independently seed and observe
 * actual latches, with two different patterns in each BIOS mapping.
 * The CR22 operation itself never accesses the aperture. */
static int run_latchreg(void)
{
    unsigned modes[4]={3u,0x12u,0x13u,0x2fu},i,v,p,keyport,cases=0,passed=0;
    RefMap map;
    PAL_VgaLatchImage l;
    PAL_VgaRegisterState regs;
    rg_u8 oracle[4];
    int read_ok,oracle_ok,equal;
    modes[3]=plane_size>N?0x2eu:0x2fu;
    fprintf(logfile,"LATCHREG build v0260; optional CR22 via GC04\n");
    for(i=0;i<(et4k?4u:3u);++i) {
        memset(&result,0,sizeof(result));
        if(!context_mode(modes[i]) || (et4k && !et_inventory()) || !map_save(&map)) {
            fprintf(logfile,"FAIL: LATCHREG mode=%02X setup\n",modes[i]);
            return 0;
        }
        for(v=0;v<(et4k?4u:2u);++v) {
            if(!seed(v,&map)) return 0;
            keyport=(inp(0x3cc)&1u)?0x3d8u:0x3b8u;
            if(et4k && v>=2u) {
                /* Candidate full disable as in QUAL; actual KEY behavior
                 * is board-specific. Test capture before any reenable. */
                outp(keyport,0x29); outp(0x3bf,1);
            }
            for(p=0;p<4u;++p) result.expected_latch[p]=pattern(p,SEED_ADDR,v);
            memset(&l,0,sizeof(l)); memset(oracle,0,sizeof(oracle));
            /* Exercise the same preceding register capture as resident VDD. */
            read_ok=pal_vga_register_capture(&io.ports,&regs) &&
                    pal_vga_read_latches_cr22(&io.ports,&l) && map_matches(&map);
            if(et4k && v>=2u) { outp(0x3bf,3); outp(keyport,0xa0); }
            oracle_ok=inspect(&map,oracle,v);
            equal=read_ok && !memcmp(l.bytes,result.expected_latch,4u);
            fprintf(logfile,"LATCHREG mode=%02X variant=%u key=%s expected=",modes[i],v,
                    !et4k?"n/a":v<2u?"enabled":"disable-candidate");
            for(p=0;p<4u;++p) fprintf(logfile,"%s%02X",p?",":"",(unsigned)result.expected_latch[p]);
            fprintf(logfile," CR22=");
            for(p=0;p<4u;++p) fprintf(logfile,"%s%02X",p?",":"",(unsigned)l.bytes[p]);
            fprintf(logfile," oracle=");
            for(p=0;p<4u;++p) fprintf(logfile,"%s%02X",p?",":"",(unsigned)oracle[p]);
            fprintf(logfile," read=%s compare=%s oracle+VRAM=%s\n",
                    read_ok?"PASS":"FAIL",equal?"PASS":"FAIL",oracle_ok?"PASS":"FAIL");
            ++cases; if(equal && oracle_ok) ++passed;
            if(fflush(logfile)!=0) return 0;
        }
    }
    fprintf(logfile,"LATCHREG passed=%u/%u\n",passed,cases);
    return passed==cases;
}


/* Sparse physical cross-view test of the documented ET4000 packed
 * segment hypothesis. No production decoder or latch assumption is
 * used. Test both endpoints of EVERY 4KiB aperture block, plus adjacent
 * untouched guard rows. Distinct four-plane tags across all 16 banks.
 * At most 15,360 byte accesses to graphics VRAM in all phases. */
#define PACK_BANKS 16u
#define PACK_SAMPLES 64u
#define PACK_TAGS (PACK_BANKS*PACK_SAMPLES*4u)
static unsigned pack_row(unsigned sample)
{
    static const unsigned edge[4]={0u,1u,1022u,1023u};
    return (sample/4u)*1024u+edge[sample&3u];
}
static int pack_endpoint(unsigned sample)
{ return (sample&3u)==0u || (sample&3u)==3u; }
static int pack_written(unsigned bank,unsigned sample,unsigned plane)
{ return pack_endpoint(sample) && ((bank+sample+plane)&1u)==0u; }
static rg_u8 pack_tag(unsigned bank,unsigned sample,unsigned plane)
{
    /* Distinct for each bank at a fixed sample/plane. All original
     * tags <128; the high bit marks an actual packed write. */
    return (rg_u8)((bank*(2u*plane+1u)+sample*(2u*plane+3u)+31u*plane)&127u);
}
/* Independent sequential plane view, 64KiB per plane page. Four
 * proposed packed segments within each such page. phase 0 seeds,
 * phase 1 proves all tags and guards, phase 2 checks final effects. */
static int pack_reference(const RefMap *m,unsigned phase)
{
    unsigned page,p,b,s,bank,off,matched=0,errors=0;
    rg_u8 want,got;
    if(!map_enter(m)) return 0;
    for(page=0;page<4u;++page) {
        if(!reference_page(page)) return 0;
        for(p=0;p<4u;++p) {
            if(!reference_set(m,phase?4u:0u,phase?p:1u<<p)) return 0;
            for(b=0;b<4u;++b) {
                bank=page*4u+b;
                for(s=0;s<PACK_SAMPLES;++s) {
                    off=b*16384u+pack_row(s);
                    want=pack_tag(bank,s,p);
                    if(!phase) { raw_write(off,want); ++matched; }
                    else {
                        if(phase==2u && pack_written(bank,s,p)) want^=128u;
                        got=raw_read(off);
                        if(got==want) ++matched;
                        else {
                            if(errors<8u) fprintf(logfile,
                                "PACKBANK %s mismatch row=%lu plane=%u expected=%02X got=%02X\n",
                                phase==1u?"baseline":"final",(rg_offset)page*N+off,p,
                                (unsigned)want,(unsigned)got);
                            ++errors;
                        }
                    }
                }
            }
        }
    }
    fprintf(logfile,"PACKBANK %s=%u/%u\n",
            !phase?"seeded":phase==1u?"baseline":"final target+guards",matched,PACK_TAGS);
    return matched==PACK_TAGS;
}
static int run_packbank(void)
{
    RefMap m;
    unsigned b,other,s,p,off,matched=0,errors=0,writes=0,per_bank;
    rg_u8 want,got;
    int final_ok,restore_ok;
    fprintf(logfile,"PACKBANK build v0263; sparse packed mode 2E vs raw plane pages\n");
    if(!context_mode(0x2eu) || !et_inventory() || !map_save(&m) ||
       (m.old[1]&14u)!=14u || (m.old[5]&0x50u)!=0x40u ||
       (m.old[6]&15u)!=5u) {
        fprintf(logfile,"FAIL: PACKBANK initial BIOS mode/layout or segmented extension\n");
        return 0;
    }
    fprintf(logfile,"PACKBANK mode=2E SR04=%02X GC05=%02X GC06=%02X CR36=%02X CR37=%02X SR06=%02X SR07=%02X AC16=%02X entry=%02X\n",
            m.old[1],m.old[5],m.old[6],result.cr[4],result.cr[5],
            result.sr[0],result.sr[1],result.attr16,m.bank);
    if(!pack_reference(&m,0) || !pack_reference(&m,1)) goto fail;
    if(!addr_guest_map(&m,15u,0)) goto fail;
    /* Sweep all read banks while the write bank is different.
     * Observe all four byte lanes at every sampled endpoint. */
    for(b=0;b<PACK_BANKS;++b) {
        per_bank=0; other=(b+1u)%PACK_BANKS;
        if(!mem_bank(b,other)) goto fail;
        for(s=0;s<PACK_SAMPLES;++s) if(pack_endpoint(s)) {
            for(p=0;p<4u;++p) {
                off=pack_row(s)*4u+p;
                want=pack_tag(b,s,p); got=cpu_read(0xa000u,off);
                if(got==want) { ++matched; ++per_bank; }
                else {
                    if(errors<8u) fprintf(logfile,
                        "PACKBANK read mismatch bank=%X off=%04X row=%lu plane=%u expected=%02X got=%02X\n",
                        b,off,(rg_offset)b*16384UL+pack_row(s),p,(unsigned)want,(unsigned)got);
                    ++errors;
                }
            }
        }
        fprintf(logfile,"PACKBANK read bank=%X write=%X hits=%u/128\n",b,other,per_bank);
    }
    fprintf(logfile,"PACKBANK packed reads=%u/2048\n",matched);
    /* No packed readback is used to verify writes. Two alternating
     * lanes per endpoint, all other seeded bytes are guards. Read
     * bank deliberately differs from write bank. */
    for(b=0;b<PACK_BANKS;++b) {
        other=(b+1u)%PACK_BANKS;
        if(!mem_bank(other,b)) goto fail;
        for(s=0;s<PACK_SAMPLES;++s) for(p=0;p<4u;++p) {
            if(!pack_written(b,s,p)) continue;
            cpu_write(0xa000u,pack_row(s)*4u+p,(rg_u8)(pack_tag(b,s,p)^128u));
            ++writes;
        }
        fprintf(logfile,"PACKBANK write bank=%X read=%X\n",b,other);
    }
    fprintf(logfile,"PACKBANK packed writes=%u/1024\n",writes);
    final_ok=pack_reference(&m,2);
    restore_ok=map_exit(&m);
    fprintf(logfile,"PACKBANK mapping controls restored=%s\n",restore_ok?"PASS":"FAIL");
    fprintf(logfile,"PACKBANK result=%s\n",
            matched==2048u && writes==1024u && final_ok && restore_ok?"PASS":"FAIL");
    return matched==2048u && writes==1024u && final_ok && restore_ok;
fail:
    (void)map_exit(&m);
    fprintf(logfile,"FAIL: PACKBANK reference/bank/register control\n");
    return 0;
}

/* Exercise the observed setup prefix on a disposable real-DOS adapter.
 * BIOS text recovery is owned by main. Keep the DOS logger out of the
 * reset window and observe latches before any post-reset VRAM read. */
static int reset_inventory_equal(const ET4K_ExtRegisters *a,const ET4K_ExtRegisters *b)
{
    return a->valid && b->valid && !memcmp(a->crtc32_37,b->crtc32_37,6u) &&
           !memcmp(a->seq6_7,b->seq6_7,2u) && a->bank==b->bank && a->attr16==b->attr16;
}
static void reset_attr16(unsigned value)
{
    (void)inp(0x3da);
    outp(0x3c0,0x16); outp(0x3c0,value);
}
static int reset_check_vram(const RefMap *map,unsigned variant,int font_written)
{
    unsigned p,page;
    rg_offset k;
    int ok=map_enter(map);
    for(p=0;ok && p<4u;++p) {
        ok=reference_set(map,4,p);
        for(page=0;ok && page<4u;++page) {
            ok=reference_page(page);
            for(k=0;ok && k<N;++k) {
                rg_u8 want=pattern(p,page*N+k,variant),got=raw_read((unsigned)k);
                if(font_written && p==2 && !page && (k==4095 || k==4096)) want^=255;
                if(got!=want) {
                    mismatch(p*plane_size+page*N+k,want,got);
                    ok=0;
                }
            }
        }
    }
    if(!map_exit(map)) ok=0;
    return ok;
}
/* Observed GC00..08 from the trace. Verify the original A000 bank
 * before any KEY recovery or reference_map reprogramming. Earlier
 * sequencer and indexed-control checks must already have completed. */
static const rg_u8 reset_gc_data[9]={0,0,0,0,0,0,5,15,255};
static const rg_u8 return_gc_data[9]={0,0,0,0,0,0x10,0x0e,0,255};
static int reset_set_gc(const rg_u8 *data)
{
    unsigned i;
    for(i=0;i<9u;++i) if(!reg_write(GC,i,data[i])) return 0;
    return 1;
}
static int reset_check_aperture(unsigned bank,unsigned variant)
{
    unsigned i;
    int ok=1;
    for(i=0;i<9u;++i)
        if(reg_read(GC,i)!=reset_gc_data[i]) return 0;
    for(i=0;i<4u && ok;++i) {
        if(!reg_write(GC,4,i)) ok=0;
        else ok=raw_read(ORACLE_ADDR)==pattern(i,bank*N+ORACLE_ADDR,variant);
    }
    return reg_write(GC,4,0) && ok;
}
/* Check the odd/even text pair on both sides of the font upload.
 * In the memory pass leave two changed bytes for the independent
 * full-VRAM comparison. In the latch pass only program registers. */
static int return_text_pair(unsigned variant)
{
    unsigned p;
    for(p=0;p<2u;++p) {
        unsigned got=cpu_read(0xb800u,ORACLE_ADDR+p), want=pattern(p,ORACLE_ADDR,variant);
        if(got!=want) {
            fprintf(logfile,"B800 offset=%04X expected=%02X got=%02X\n",ORACLE_ADDR+p,want,got);
            return 0;
        }
    }
    return 1;
}
static int return_layout_write(unsigned port,unsigned index,unsigned value)
{
    if(reg_write(port,index,value)) return 1;
    fprintf(logfile,"RETURN port=%04X index=%02X requested=%02X readback=%03X\n",
            port,index,value,reg_read(port,index));
    return 0;
}
static int return_font_access(unsigned variant,int measure_latches)
{
    unsigned off;
    if(!measure_latches && !return_text_pair(variant)) return 0;
    if(!return_layout_write(SEQ,2,4) || !return_layout_write(SEQ,4,7) ||
       !return_layout_write(GC,5,0) || !return_layout_write(GC,6,4)) return 0;
    if(!measure_latches) {
        for(off=4095;off<=4096;++off) {
            unsigned got=cpu_read(0xa000u,off),want=pattern(0,off,variant);
            if(got!=want) {
                fprintf(logfile,"A000 offset=%04X expected=%02X got=%02X\n",off,want,got);
                return 0;
            }
            cpu_write(0xa000u,off,(rg_u8)(pattern(2,off,variant)^255u));
        }
    }
    if(!return_layout_write(SEQ,2,3) || !return_layout_write(SEQ,4,2) ||
       !return_layout_write(GC,5,0x10) || !return_layout_write(GC,6,0x0e)) return 0;
    return measure_latches || return_text_pair(variant);
}
static int reset_setup_failed(unsigned mode,const char *step)
{
    fprintf(logfile,"RESET mode=%02X failed at %s\n",mode,step);
    return 0;
}
/* The RESET suite runs exclusively on the seeded disposable adapter.
 * Bank zero contains both the verified scratch row and the latch seed;
 * the two addresses have different byte patterns in all four planes. */
static int reset_latches_match(unsigned bank,unsigned variant,PAL_VgaLatchImage *latch)
{
    PAL_VgaLatchScratch scratch;
    unsigned i;
    scratch.address=ORACLE_ADDR;
    for(i=0;i<4u;++i) scratch.original[i]=pattern(i,ORACLE_ADDR,variant);
    if(!et4k_snapshot_latches(&io,store.capacity,1,(rg_u8)((bank<<4)|bank),
                              &scratch,latch)) return 0;
    for(i=0;i<4u;++i)
        if(latch->bytes[i]!=pattern(i,SEED_ADDR,variant)) return 0;
    return 1;
}
static void report_reset_latches(const char *stage,unsigned variant,const PAL_VgaLatchImage *latch)
{
    unsigned i;
    fprintf(logfile,"Latch %s expected=",stage);
    for(i=0;i<4u;++i) fprintf(logfile,"%s%02X",i?",":"",(unsigned)pattern(i,SEED_ADDR,variant));
    fprintf(logfile," observed=");
    if(latch->valid)
        for(i=0;i<4u;++i) fprintf(logfile,"%s%02X",i?",":"",(unsigned)latch->bytes[i]);
    else fprintf(logfile,"unavailable (scratch transfer failed)");
    fputc('\n',logfile);
}
/* Called blanked, outside the DAC continuation witness. Reuse the
 * existing register workspaces to compare all palette components. */
static void reset_read_palette(PAL_VgaRegisterState *state)
{
    unsigned i,c;
    for(i=0;i<sizeof(state->attr);++i)
        state->attr[i]=pal_vga_attr_read(&io.ports,0x3da,i);
    outp(0x3c7,0);
    for(i=0;i<256u;++i)
        for(c=0;c<3u;++c) state->dac[i][c]=(rg_u8)inp(0x3c9);
}

/* Run the stock zero write only on a live zero byte, at the selected
 * address, PAS clear. A subsequent zero should select index zero. It
 * also remains a zero if hardware unexpectedly stayed in data phase. */
static int reset_attr_repeat(unsigned index,unsigned bank,unsigned misc)
{
    unsigned selector,prior=256u,after=256u,next=256u;
    (void)inp(0x3da);
    outp(0x3c0,index);
    selector=inp(0x3c0)&63u;
    if(selector==index && (unsigned)inp(0x3cc)==misc && (unsigned)inp(0x3cd)==bank) {
        prior=inp(0x3c1);
        if(!prior) {
            outp(0x3c0,0);
            if((inp(0x3c0)&63u)==index && (unsigned)inp(0x3cc)==misc && (unsigned)inp(0x3cd)==bank)
                after=inp(0x3c1);
            if(!after) {
                outp(0x3c0,0);
                next=inp(0x3c0)&63u;
            }
        }
    }
    fprintf(logfile,"AC%02X prior=%03X after=%03X next=%03X %s\n",
            index,prior,after,next,(!prior && !after && !next)?"PASS":"FAIL");
    return !prior && !after && !next;
}
static int run_reset_case(unsigned mode,unsigned bank,int measure_latches,int to_text)
{
    ET4K_ExtRegisters before,after;
    RefMap map,post;
    PAL_VgaLatchImage entry_latch,post_latch;
    unsigned i,clock,misc,cr31,cr3f,cr3f_after,cr3f_echo=256u;
    unsigned key_before,key_after,bank_after,variant=mode==3u?1u:2u;
    unsigned old_ac,trial_ac,observed_ac,observed_attr16,dac_r,dac_g,dac_b;
    unsigned long saved_seq;
    rg_u8 entry_gc[9];
    static const rg_u8 seq_graphics[]={3,1,15,0,6}, seq_text[]={3,0,3,0,2};
    const rg_u8 *seq_setup=to_text?seq_text:seq_graphics;
    const rg_u8 *gc_setup=to_text?return_gc_data:reset_gc_data;
    unsigned target_misc=to_text?0x67u:0xe3u, target_clock=to_text?0u:1u;
    int lock_controls=0,palette_ok,attributes=0,programmed,release,inventory,latch_ok=-1,ram=-1,control,live=-1,visible=1;
    fprintf(logfile,"RESET mode=%02X pass=%s\n",mode,measure_latches?"latches":"memory");
    /* Establish the full memory baseline before the operation under
     * test, then load the known latch row without writing memory. */
    if(!context_mode(mode) || !(inp(0x3cc)&1u) || !et_inventory() ||
       !reference_page(bank) || !map_save(&map) || !seed(variant,&map) ||
       !et4k_capture_extensions(&io.ports,&before,1))
        return reset_setup_failed(mode,"entry layout/KEY/seed");
    if(!reset_check_vram(&map,variant,0)) return reset_setup_failed(mode,"entry VRAM");
    if(measure_latches) {
        if(!map_enter(&map) || !reference_page(0) || !reference_set(&map,4,0))
            return reset_setup_failed(mode,"entry latch seed mapping");
        (void)raw_read(SEED_ADDR);
        if(!map_exit(&map)) return reset_setup_failed(mode,"entry map restore");
        if(!reset_latches_match(bank,variant,&entry_latch)) {
            report_reset_latches("entry",variant,&entry_latch);
            return reset_setup_failed(mode,"entry mode-1 latch witness");
        }
    }
    cr31=reg_read(0x3d4u,0x31); cr3f=reg_read(0x3d4u,0x3f);
    clock=reg_read(SEQ,1); misc=inp(0x3cc);
    if(cr31>255u || cr3f>255u || clock>255u || (before.crtc32_37[2]&0xb4u) ||
       (before.crtc32_37[3]&0x40u)) {
        fprintf(logfile,"CR31=%02X CR34=%02X CR35=%02X CR3F=%02X SR01=%02X\n",
                cr31,(unsigned)before.crtc32_37[2],(unsigned)before.crtc32_37[3],cr3f,clock);
        return reset_setup_failed(mode,"entry control profile");
    }

    if(to_text) {
        if(mode!=0x12 || misc!=0xe3 || before.bank || (clock&~32u)!=1u ||
           reg_read(SEQ,4)!=6u || before.crtc32_37[2]!=8u || cr31 || cr3f ||
           before.seq6_7[0] || before.seq6_7[1]!=0xfc || before.attr16)
            return reset_setup_failed(mode,"graphics-to-text entry inventory");
        for(i=0;i<9u;++i) {
            unsigned actual=reg_read(GC,i);
            if(actual>255u) return reset_setup_failed(mode,"entry GC selector");
            entry_gc[i]=(rg_u8)actual;
        }
    }
    /* Same reversible palette-bypass challenge as PALVCTX QUAL. */
    reset_attr16(before.attr16^0x80u);
    key_before=pal_vga_attr_read(&io.ports,0x3da,0x16);
    reset_attr16(before.attr16);
    if(key_before!=(before.attr16^0x80u) ||
       pal_vga_attr_read(&io.ports,0x3da,0x16)!=before.attr16)
        return reset_setup_failed(mode,"entry AC16 access");

    reset_read_palette(&registers);
    registers.dac[240][0]=0x11; registers.dac[240][1]=0x22; registers.dac[240][2]=0x33;
    old_ac=pal_vga_attr_read(&io.ports,0x3da,0);
    trial_ac=(old_ac==0x12u)?0x13u:0x12u;
    /* Leave both interfaces in a distinguishable continuation state. */
    outp(0x3c8,240); outp(0x3c9,4); outp(0x3c9,5); outp(0x3c9,6);
    outp(0x3c8,240); outp(0x3c9,0x11);
    (void)inp(0x3da); outp(0x3c0,0); /* PAS clear, data phase */
    if(!reg_write(SEQ,1,clock&~0x20u)) return reset_setup_failed(mode,"entry clock");
    outp(0x3bf,3); (void)inp(0x3cc); outp(0x3d8,0xa0);
    programmed=reg_write(SEQ,0,1u) && reg_write(SEQ,1,target_clock) &&
               reg_write(SEQ,2,to_text?3u:15u) && reg_write(SEQ,3,0) && reg_write(SEQ,4,to_text?2u:6u);
    if(programmed) {
        outp(0x3c2,target_misc);
        programmed=(unsigned)inp(0x3cc)==target_misc &&
            reg_write(0x3d4u,0x34u,before.crtc32_37[2]) &&
            reg_write(0x3d4u,0x31u,cr31) &&
            reg_write(SEQ,6,before.seq6_7[0]) && reg_write(SEQ,7,before.seq6_7[1]);
    }
    release=reg_write(SEQ,0,3u);
    if(!release || !programmed) {
        fprintf(logfile,"RESET mode=%02X setup=%d release=%d\n",mode,programmed,release);
        return 0;
    }
    saved_seq=0;
    for(i=1;i<=4u;++i) {
        unsigned value=reg_read(SEQ,i);
        if(value>255u) return reset_setup_failed(mode,"released selector");
        saved_seq=(saved_seq<<8)|value;
    }
    /* Original traffic issued zero; never substitute it for a changed
     * or nonzero entry byte while the register contract is unknown. */
    cr3f_after=reg_read(0x3d4u,0x3fu);
    if(cr3f==0 && cr3f_after==0 && reg_write(0x3d4u,0x3fu,0))
        cr3f_echo=reg_read(0x3d4u,0x3fu);
    bank_after=inp(0x3cd);
    for(i=0;i<6u;++i)
        if(reg_read(0x3d4u,0x32u+i)!=before.crtc32_37[i]) visible=0;
    for(i=0;i<2u;++i)
        if(reg_read(SEQ,6u+i)!=before.seq6_7[i]) visible=0;
    if(reg_read(0x3d4u,0x31u)!=cr31 || (unsigned)inp(0x3cc)!=target_misc) visible=0;
    if(to_text) for(i=0;i<9u;++i) if(reg_read(GC,i)!=entry_gc[i]) visible=0;
    if(!reg_write(SEQ,1,target_clock|32u)) return reset_setup_failed(mode,"post-reset blank");
    outp(0x3c0,trial_ac); /* First AC operation since reset entry */
    observed_ac=pal_vga_attr_read(&io.ports,0x3da,0);
    (void)inp(0x3da); outp(0x3c0,0); outp(0x3c0,old_ac);
    /* Reproduce both observed post-release AC transactions while SR01
     * is unblanked. Leave the partial DAC write untouched. */
    if(cr3f_echo==0 && visible && bank_after==before.bank && before.attr16==0 &&
       reset_set_gc(gc_setup) && reg_write(SEQ,1,target_clock)) {
        attributes=reset_attr_repeat(0x16u,bank_after,target_misc) && reset_attr_repeat(0x17u,bank_after,target_misc);
        if(attributes) {
            outp(0x3bf,1);
            lock_controls=(unsigned)inp(0x3cc)==target_misc;
            outp(0x3d8,0x29);
            lock_controls=lock_controls && (unsigned)inp(0x3cc)==target_misc && inp(0x3cd)==(int)bank_after &&
                          reg_read(0x3d4,0x31)==0 && reg_read(0x3d4,0x3f)==0;
            for(i=0;i<5u;++i) if(reg_read(SEQ,i)!=seq_setup[i]) lock_controls=0;
            for(i=0;i<6u;++i)
                if(reg_read(0x3d4,0x32u+i)!=before.crtc32_37[i]) lock_controls=0;
            for(i=0;i<2u;++i)
                if(reg_read(SEQ,6u+i)!=before.seq6_7[i]) lock_controls=0;
            for(i=0;i<9u;++i) if(reg_read(GC,i)!=gc_setup[i]) lock_controls=0;
            if(to_text && lock_controls) live=return_font_access(variant,measure_latches);
        }
        if(!reg_write(SEQ,1,target_clock|32u)) return reset_setup_failed(mode,"post-attribute blank");
    }
    outp(0x3c9,0x22); outp(0x3c9,0x33);
    outp(0x3c7,240);
    dac_r=inp(0x3c9); dac_g=inp(0x3c9); dac_b=inp(0x3c9);
    reset_read_palette(&verification);
    palette_ok=!memcmp(registers.attr,verification.attr,sizeof(registers.attr)) &&
               !memcmp(registers.dac,verification.dac,sizeof(registers.dac));
    fprintf(logfile,"Standard attributes and full DAC palette=%s\n",palette_ok?"PASS":"FAIL");
    observed_attr16=pal_vga_attr_read(&io.ports,0x3da,0x16);
    control=bank_after==before.bank && saved_seq==(to_text?0x00030002UL:0x010f0006UL);
    if(!to_text && !measure_latches && lock_controls && control && visible && observed_attr16==before.attr16 && cr3f_echo==0)
        live=reset_check_aperture(bank,variant);
    reset_attr16(before.attr16^0x80u);
    key_after=pal_vga_attr_read(&io.ports,0x3da,0x16);

    /* Re-enable only after measuring accessibility. Restore AC16, then
     * require matched memory controls before using the aperture. */
    outp(0x3bf,3); outp(0x3d8,0xa0);
    reset_attr16(before.attr16);
    inventory=et4k_capture_extensions(&io.ports,&after,1) && reset_inventory_equal(&before,&after);
    result.mismatch_valid=0;
    if(inventory && control) {
        if(measure_latches) latch_ok=reset_latches_match(bank,variant,&post_latch);
        else if(!to_text || live==1) ram=map_save(&post) && reset_check_vram(&post,variant,to_text);
    }
    if(measure_latches) {
        report_reset_latches("entry",variant,&entry_latch);
        if(latch_ok>=0) report_reset_latches("post-release/rekey",variant,&post_latch);
    }
    fprintf(logfile,"RESET mode=%02X bank=%02X/%02X Misc=%02X/%02X SR01-04=%08lX "
            "CR34=%02X CR31=%02X SR06/07=%02X/%02X\n",mode,(unsigned)before.bank,bank_after,
            misc,target_misc,saved_seq,(unsigned)before.crtc32_37[2],cr31,(unsigned)before.seq6_7[0],
            (unsigned)before.seq6_7[1]);
    fprintf(logfile,"CR3F before=%02X after=%02X zero-repeat=%s\n",cr3f,cr3f_after,
            cr3f || cr3f_after?"SKIPPED":cr3f_echo==0?"PASS":"FAIL");
    fprintf(logfile,"AC16 trial before=%02X after=%02X expected=%02X; "
            "rekeyed inventory=%s latches=%s full VRAM=%s\n",key_before,key_after,
            (unsigned)(before.attr16^0x80u),inventory?"PASS":"FAIL",
            latch_ok<0?"SKIPPED":latch_ok?"PASS":"FAIL",
            ram<0?"SKIPPED":ram?"PASS":"FAIL");
    if(result.mismatch_valid)
        fprintf(logfile,"VRAM offset=%lu expected=%02X got=%02X\n",result.mismatch,result.want,result.got);
    fprintf(logfile,"Owner KEY 01/Misc/29 live inventory=%s\n",lock_controls?"PASS":"FAIL");
    fprintf(logfile,"AC16 entry/observed=%02X/%02X AC phase=%s DAC continuation=%02X,%02X,%02X\n",
            (unsigned)before.attr16,observed_attr16,observed_ac==trial_ac?"PASS":"FAIL",
            dac_r,dac_g,dac_b);
    if(to_text) fprintf(logfile,"B800 text and A000 font %s=%s\n",
                       measure_latches?"register sequence":"aperture checks",live==1?"PASS":"FAIL");
    else fprintf(logfile,"Post-release indexed controls before rekey=%s A000 plane reads=%s\n",
            visible?"PASS":"FAIL",live<0?"SKIPPED":live?"PASS":"FAIL");
    return (measure_latches?latch_ok==1:(live==1 && ram==1)) && visible && observed_attr16==before.attr16 && observed_ac==trial_ac &&
           dac_r==0x11u && dac_g==0x22u && dac_b==0x33u &&
           attributes && lock_controls && (!to_text || live==1) && palette_ok && control && inventory && key_after==key_before &&
           cr3f==0 && cr3f_echo==0;
}
static int run_text_return(void)
{
    int memory=run_reset_case(0x12u,0,0,1);
    int latches=run_reset_case(0x12u,0,1,1);
    fprintf(logfile,"RETURN graphics-to-text memory=%s latches=%s\n",
            memory?"PASS":"FAIL",latches?"PASS":"FAIL");
    return memory && latches;
}
static int run_reset(void)
{
    int text,graphics,text_latches,graphics_latches;
    fprintf(logfile,"RESET build v0304: stock setup prefix; ET4000AX 1 MiB\n");
    text=run_reset_case(3u,0,0,0);
    graphics=run_reset_case(0x12u,1u,0,0);
    text_latches=run_reset_case(3u,0,1,0);
    graphics_latches=run_reset_case(0x12u,1u,1,0);
    fprintf(logfile,"Memory passes text=%s planar=%s; latch passes text=%s planar=%s\n",
            text?"PASS":"FAIL",graphics?"PASS":"FAIL",text_latches?"PASS":"FAIL",
            graphics_latches?"PASS":"FAIL");
    text=text && text_latches; graphics=graphics && graphics_latches;
    fprintf(logfile,"RESET text=%s planar=%s\n",text?"PASS":"FAIL",graphics?"PASS":"FAIL");
    return text && graphics;
}

int main(int argc,char **argv)
{
    unsigned modes[4]={3u,0x12u,0x13u,0x2fu};
    rg_offset scratch[4];
    unsigned i;
    int ok, text_ok=1, code=0, access=0, context=0, cross=0, memory=0, address=0, qual=0, latchreg=0, packbank=0, reset=0, text_return=0;
    logfile=fopen("PALVCTX.TXT","w");
    if(!logfile) { puts("Unable to open PALVCTX.TXT"); return 2; }
    fprintf(logfile,"PALETTIUM PALVCTX BUILD %s\n",argc>1 && !strcmp(argv[1],"RETURN")?"v0307":argc>1 && !strcmp(argv[1],"RESET")?"v0304":"v0221");
    if(argc>=2 && !strcmp(argv[1],"ACCESS")) { access=1; --argc; ++argv; }
    else if(argc>=2 && !strcmp(argv[1],"CONTEXT")) { context=1; --argc; ++argv; }
    else if(argc>=2 && !strcmp(argv[1],"CROSS")) { cross=1; --argc; ++argv; }
    else if(argc>=2 && !strcmp(argv[1],"ADDR")) { address=1; --argc; ++argv; }
    else if(argc>=2 && !strcmp(argv[1],"RETURN")) { text_return=1; --argc; ++argv; }
    else if(argc>=2 && !strcmp(argv[1],"RESET")) { reset=1; --argc; ++argv; }
    else if(argc>=2 && !strcmp(argv[1],"PACKBANK")) { packbank=1; --argc; ++argv; }
    else if(argc>=2 && !strcmp(argv[1],"LATCHREG")) { latchreg=1; --argc; ++argv; }
    else if(argc>=2 && !strcmp(argv[1],"QUAL")) { qual=1; --argc; ++argv; }
    else if(argc>=2 && !strcmp(argv[1],"MEMORY")) { memory=1; --argc; ++argv; }
    if(argc==3 && !strcmp(argv[1],"ET4K")) {
        if(!strcmp(argv[2],"256")) et4k=1;
        else if(!strcmp(argv[2],"512")) { et4k=1; plane_size=2UL*N; }
        else if(!strcmp(argv[2],"1024")) { et4k=1; plane_size=4UL*N; }
    }
    store.capacity=4UL*plane_size;
    scratch[0]=plane_size-1;
    scratch[1]=et4k && plane_size>N?N:0;
    scratch[2]=plane_size/2UL+1;
    modes[3]=plane_size>N?0x2eu:0x2fu;
    scratch[3]=plane_size-257UL;
    if(!et4k && (argc!=2 || strcmp(argv[1],"256"))) {
        fprintf(logfile,"FAIL: usage PALVCTX 256 or PALVCTX ET4K 256|512|1024; optional ACCESS, CONTEXT, CROSS, MEMORY, ADDR, QUAL, LATCHREG, PACKBANK RESET or RETURN before board\n");
        code=2;
    } else if((reset || text_return) && (!et4k || store.capacity!=1048576UL)) {
        fprintf(logfile,"FAIL: usage PALVCTX %s ET4K 1024 (confirmed 1MiB only)\n",text_return?"RETURN":"RESET");
        code=2;
    } else if(packbank && (!et4k || store.capacity!=1048576UL)) {
        fprintf(logfile,"FAIL: usage PALVCTX PACKBANK ET4K 1024 (confirmed 1MiB only)\n");
        code=2;
    } else if(under_windows()) {
        fprintf(logfile,"FAIL: Windows detected; run outside Windows\n");
        code=2;
    } else if(!ordinary_text()) {
        fprintf(logfile,"FAIL: initial BIOS mode 03 page 0 80x25 required\n");
        code=2;
    } else {
        fprintf(logfile,"Board=%s capacity=%lu bytes\n",et4k?"ET4000AX":"base VGA",store.capacity);
        save_text();
        if(access || context || cross || memory || address || qual || latchreg || packbank || reset || text_return) {
            fprintf(logfile,"Starting %s suite\n",text_return?"graphics-to-text return":reset?"sequencer reset":packbank?"packed bank":latchreg?"latch register":qual?"qualification":address?"address":memory?"memory":cross?"cross":context?"context":"access");
            if(fflush(logfile)!=0) code=2;
            else {
                ok=text_return?run_text_return():reset?run_reset():packbank?run_packbank():latchreg?run_latchreg():qual?run_qual():address?run_address():memory?run_memory():context || cross?run_context(cross):run_access();
                text_ok=restore_text();
                fprintf(logfile,"Text restored=%s\n",text_ok?"03 page 0":"FAILED");
                if(!ok || !text_ok) code=1;
            }
        } else for(i=0;i<(et4k?4u:3u);++i) {
            fprintf(logfile,"Starting mode %02X scratch=%lu\n",modes[i],scratch[i]);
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
