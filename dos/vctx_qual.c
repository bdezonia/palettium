/* SPDX-License-Identifier: Apache-2.0 */
#include "vctx_qual.h"
#include <string.h>

static unsigned rd(const PAL_VgaPaletteIo *io,unsigned p)
{ return io->in_port(io->cookie,p); }
static void wr(const PAL_VgaPaletteIo *io,unsigned p,unsigned b)
{ io->out_port(io->cookie,p,(rg_u8)b); }
static unsigned status(const PAL_VgaPaletteIo *io)
{ return rd(io,0x3ccu)&1u?0x3dau:0x3bau; }
static void rgb(const PAL_VgaPaletteIo *io,unsigned addr,const rg_u8 *b,unsigned n)
{
    unsigned i;
    wr(io,0x3c8u,addr);
    for(i=0;i<n;++i) wr(io,0x3c9u,b[i]);
}
static void rgb_read(const PAL_VgaPaletteIo *io,unsigned addr,rg_u8 *b)
{
    unsigned i;
    wr(io,0x3c7u,addr);
    for(i=0;i<3u;++i) b[i]=(rg_u8)(rd(io,0x3c9u)&63u);
}
static void attr_set(const PAL_VgaPaletteIo *io,unsigned st,unsigned idx,unsigned b)
{
    (void)rd(io,st);
    wr(io,0x3c0u,idx); wr(io,0x3c0u,b);
    (void)rd(io,st);
}
static unsigned attr_get(const PAL_VgaPaletteIo *io,unsigned st,unsigned idx)
{
    (void)rd(io,st); wr(io,0x3c0u,idx);
    return rd(io,0x3c1u);
}
int pal_vctx_qual_dac(const PAL_VgaPaletteIo *io,FILE *f)
{
    static const rg_u8 original[3]={11,27,43}, next[3]={7,49,23}, other[3]={19,35,51};
    rg_u8 got[3],expect[3],neighbor[3],partial[2][3];
    unsigned n,i,immediate=0,buffered=0,control=1;
    for(n=1;n<=3u;++n) {
        rgb(io,255,original,3); rgb(io,0,other,3);
        rgb_read(io,255,got);
        if(memcmp(got,original,3)) control=0;
        rgb(io,255,next,n);
        /* Abort a partial write by readdressing a read; no other
         * palette/port/BIOS call during the prefix. */
        rgb_read(io,255,got); rgb_read(io,0,neighbor);
        if(memcmp(neighbor,other,3)) control=0;
        memcpy(expect,original,3);
        for(i=0;i<n;++i) expect[i]=next[i];
        fprintf(f,"DAC prefix=%u observed=%02X,%02X,%02X neighbor=%s\n",
                n,(unsigned)got[0],(unsigned)got[1],(unsigned)got[2],
                memcmp(neighbor,other,3)?"FAIL":"PASS");
        if(n<3u) {
            memcpy(partial[n-1u],got,3);
            immediate+=!memcmp(got,expect,3);
            buffered+=!memcmp(got,original,3);
        } else if(memcmp(got,next,3)) control=0;
    }
    /* Readdressing with a write, rather than a read, is independent
     * evidence of whether the abandoned components were committed. */
    for(n=1;n<=2u;++n) {
        rgb(io,255,original,3); rgb(io,255,next,n);
        rgb(io,0,other,3); rgb_read(io,255,got);
        if(memcmp(got,partial[n-1u],3)) { immediate=0; buffered=0; }
        fprintf(f,"DAC write-readdress prefix=%u observed=%02X,%02X,%02X\n",
                n,(unsigned)got[0],(unsigned)got[1],(unsigned)got[2]);
    }
    rgb(io,255,original,3); rgb(io,0,other,3);
    fprintf(f,"DAC controls=%s policy=%s\n",control?"PASS":"FAIL",
            !control?"UNKNOWN":immediate==2u?"COMPONENT":buffered==2u?"TRIPLET":"UNKNOWN");
    return control;
}
/* Only modify known implemented bits while preserving original
 * out-of-mask bits. No reserved-bit probing by writing arbitrary 1s. */
static int mask_index(const PAL_VgaPaletteIo *io,FILE *f,unsigned port,
                      unsigned idx,unsigned allowed,unsigned toggle,unsigned *matches)
{
    unsigned selector=rd(io,port),old,want,got,back;
    wr(io,port,idx);
    if(rd(io,port)!=idx) { wr(io,port,selector); return 0; }
    old=rd(io,port+1u); want=old^toggle;
    wr(io,port+1u,want); got=rd(io,port+1u);
    wr(io,port+1u,old); back=rd(io,port+1u);
    wr(io,port,selector);
    fprintf(f,"MASK port=%04X index=%02X mask=%02X old=%02X wrote=%02X got=%02X restored=%02X\n",
            port,idx,allowed,old,want,got,back);
    *matches+=got==want;
    return back==old && rd(io,port)==selector;
}
int pal_vctx_qual_masks(const PAL_VgaPaletteIo *io,FILE *f)
{
    static const unsigned gm[9]={15,15,15,31,3,0x7b,15,15,255};
    static const unsigned am[5]={63,63,63,15,15};
    unsigned i,idx,old,want,got,back,st=status(io),matched=0,total=0;
    for(i=0;i<9u;++i) {
        if(!mask_index(io,f,0x3ceu,i,gm[i],1,&matched)) return 0;
        ++total;
    }
    if(!mask_index(io,f,0x3c4u,2,15,1,&matched) ||
       !mask_index(io,f,0x3c4u,3,63,1,&matched) ||
       !mask_index(io,f,0x3c4u,4,14,4,&matched) ||
       !mask_index(io,f,st-6u,10,63,1,&matched) ||
       !mask_index(io,f,st-6u,11,127,1,&matched)) return 0;
    total+=5u;
    /* Palette index 2 and AC11-14, all with PAS clear and blanked. */
    for(i=0;i<5u;++i) {
        idx=i?16u+i:2u;
        old=attr_get(io,st,idx); want=old^1u;
        attr_set(io,st,idx,want); got=attr_get(io,st,idx);
        attr_set(io,st,idx,old); back=attr_get(io,st,idx);
        (void)rd(io,st);
        fprintf(f,"MASK AC index=%02X mask=%02X old=%02X wrote=%02X got=%02X restored=%02X\n",
                idx,am[i],old,want,got,back);
        if(back!=old) return 0;
        matched+=got==want; ++total;
    }
    fprintf(f,"MASK preservation matches=%u/%u\n",matched,total);
    return 1;
}
int pal_vctx_qual_status(const PAL_VgaPaletteIo *io,FILE *f)
{
    unsigned st=status(io),selector=rd(io,0x3c4u),clock,blank,prev,b;
    unsigned long i,counts[4],de,vr,complement,vr_no_de;
    unsigned old,got;
    wr(io,0x3c4u,1); clock=rd(io,0x3c5u);
    for(blank=0;blank<2u;++blank) {
        wr(io,0x3c5u,(clock&~32u)|(blank?32u:0u));
        if(rd(io,0x3c5u)!=((clock&~32u)|(blank?32u:0u))) goto fail;
        memset(counts,0,sizeof(counts)); de=vr=complement=vr_no_de=0;
        prev=rd(io,st);
        /* Bounded by reads, not CPU speed or expected retrace.
         * No timing in Hz claimed. */
        for(i=0;i<200000UL;++i) {
            b=rd(io,st);
            ++counts[((b&8u)?2u:0u)|(b&1u)];
            if((prev^b)&1u) ++de;
            if((prev^b)&8u) ++vr;
            if(!!(b&128u)!=!!(b&8u)) ++complement;
            if((b&8u) && !(b&1u)) ++vr_no_de;
            prev=b;
        }
        fprintf(f,"STATUS blank=%u samples=200000 states(00,01,08,09)=%lu,%lu,%lu,%lu DE-transitions=%lu VR-transitions=%lu bit7-complement=%lu VR-without-DE=%lu\n",
                blank,counts[0],counts[1],counts[2],counts[3],de,vr,complement,vr_no_de);
    }
    wr(io,0x3c5u,clock); wr(io,0x3c4u,selector);
    /* Independent AC reset: start in data phase, status read, then
     * index/data should select panning register and set new value. */
    old=attr_get(io,st,0x13u);
    (void)rd(io,st); wr(io,0x3c0u,0x11u); (void)rd(io,st);
    wr(io,0x3c0u,0x13u); wr(io,0x3c0u,old^1u);
    got=attr_get(io,st,0x13u);
    attr_set(io,st,0x13u,old);
    (void)rd(io,st);
    fprintf(f,"STATUS AC reset=%s\n",got==(old^1u)?"PASS":"FAIL");
    return got==(old^1u);
fail:
    wr(io,0x3c5u,clock); wr(io,0x3c4u,selector); return 0;
}
static void key_on(const PAL_VgaPaletteIo *io,unsigned st)
{
    wr(io,0x3bfu,3); wr(io,st-2u,0xa0);
}
static void key_off(const PAL_VgaPaletteIo *io,unsigned st)
{
    /* Published for later W32; candidate on AX, not assumed. */
    wr(io,st-2u,0x29); wr(io,0x3bfu,1);
}
int pal_vctx_qual_key(const PAL_VgaPaletteIo *io,rg_offset capacity,FILE *f)
{
    static const char *names[]={"enabled","mode29-only","full-disable","3BF03-only",
                               "A0-only","enable-interrupted","enable-passive","reenabled"};
    unsigned st=status(io),passive=st==0x3dau?0x3b8u:0x3d8u;
    unsigned a,bank,trial,before,after,recovered,in0,mode,gotbank,i;
    key_on(io,st);
    a=attr_get(io,st,0x16u);
    bank=rd(io,0x3cdu);
    trial=capacity>262144UL?0x10u:0;
    if(trial==bank) trial=0;
    /* Only palette-bypass bit toggled on blank display; no memory,
     * timing, clock, ROM or bus configuration writes. Readback after
     * reenable independently determines whether protection worked. */
    for(i=0;i<8u;++i) {
        key_on(io,st);
        if(i==1u) wr(io,st-2u,0x29);
        else if(i>=2u && i<7u) {
            key_off(io,st);
            if(i==3u) wr(io,0x3bfu,3);
            if(i==4u) wr(io,st-2u,0xa0);
            if(i==5u) { wr(io,0x3bfu,3); (void)rd(io,0x3ccu); wr(io,st-2u,0xa0); }
            if(i==6u) { wr(io,0x3bfu,3); wr(io,passive,0xa0); }
        }
        in0=rd(io,0x3c2u); mode=rd(io,st-2u);
        before=attr_get(io,st,0x16u);
        attr_set(io,st,0x16u,a^128u);
        after=attr_get(io,st,0x16u);
        wr(io,0x3cdu,trial); gotbank=rd(io,0x3cdu);
        key_on(io,st);
        recovered=attr_get(io,st,0x16u);
        attr_set(io,st,0x16u,a);
        wr(io,0x3cdu,bank);
        fprintf(f,"KEY %s status0=%02X mode=%02X AC16=%02X/%02X reenabled=%02X protection=%s bank=%02X->%02X\n",
                names[i],in0,mode,before,after,recovered,
                recovered==(a^128u)?"WRITABLE":recovered==a?"BLOCKED":"OTHER",trial,gotbank);
        if(attr_get(io,st,0x16u)!=a || rd(io,0x3cdu)!=bank) return 0;
        (void)rd(io,st);
        if((i==0u || i==7u) && recovered!=(a^128u)) return 0;
    }
    fprintf(f,"KEY observation controls=PASS baseline AC16=%02X bank=%02X\n",a,bank);
    return 1;
}
