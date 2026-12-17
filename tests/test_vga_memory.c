/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_memory.h"
#include "et4k_memory.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static PAL_VgaRegisterState regs;
static PAL_VgaLatchImage latch;
static PAL_VgaMemAddress addr;
static PAL_VgaWriteEffect effect;

static void init(void)
{
    memset(&regs,0,sizeof(regs));
    regs.valid=1; regs.misc=0x63; regs.seq[0]=3;
    regs.seq[2]=15; regs.seq[4]=6; regs.gc[6]=5; regs.gc[8]=255;
    addr.address=17; addr.read_plane=1; addr.write_planes=15;
    latch.valid=1; latch.bytes[0]=0x9a; latch.bytes[1]=0x3c;
    latch.bytes[2]=0xf0; latch.bytes[3]=0x67;
}

/* Independent scalar bit truth oracle. No byte-wide ALU, rotate,
 * set/reset expansion or mask implementation from production. */
static unsigned oracle_bit(unsigned mode,unsigned logic,unsigned rotate,
                           unsigned set,unsigned enable,unsigned host,
                           unsigned mask,unsigned l,unsigned p,unsigned b)
{
    unsigned old=(l>>b)&1u, d;
    if(mode==1u) return old;
    if(!(mask&(1u<<b))) return old;
    if(mode==3u) {
        if(!(host&(1u<<((b+rotate)%8u)))) return old;
        d=(set>>p)&1u;
    }
    else if(mode==2u) d=(host>>p)&1u;
    else if(enable&(1u<<p)) d=(set>>p)&1u;
    else d=(host>>((b+rotate)%8u))&1u;
    switch(logic) {
    case 1: return d && old;
    case 2: return d || old;
    case 3: return d!=old;
    default: return d;
    }
}
static void pipeline(void)
{
    unsigned mode,op,rot,enable,set,p,b,k,expected,selected,known,lo,hi;
    unsigned long cases=0;
    static const rg_u8 hosts[4]={0x00,0xff,0x81,0x56};
    static const rg_u8 masks[4]={0x00,0xff,0x5a,0x81};
    init();
    for(mode=0;mode<4u;++mode)
        for(op=0;op<4u;++op)
            for(rot=0;rot<8u;++rot)
                for(enable=0;enable<16u;++enable)
                    for(set=0;set<16u;++set)
                        for(k=0;k<4u;++k) {
                            regs.gc[5]=(rg_u8)mode;
                            regs.gc[3]=(rg_u8)(op*8u+rot);
                            regs.gc[0]=(rg_u8)set; regs.gc[1]=(rg_u8)enable;
                            regs.gc[8]=masks[k];
                            regs.seq[2]=(rg_u8)((set+enable+k)&15u);
                            addr.write_planes=(set^enable^15u)&15u;
                            selected=regs.seq[2]&addr.write_planes;
                            assert(pal_vga_memory_effect(&regs,&addr,&latch,hosts[k],&effect));
                            assert(effect.affected==selected && effect.known==selected);
                            for(p=0;p<4u;++p) if(selected&(1u<<p)) {
                                expected=0;
                                for(b=0;b<8u;++b)
                                    expected|=oracle_bit(mode,op,rot,set,enable,hosts[k],
                                                        masks[k],latch.bytes[p],p,b)<<b;
                                assert(effect.bytes[p]==expected);
                            }
                            /* Independently establish which bytes do NOT
                             * depend on any prior latch bit. */
                            latch.valid=0; known=0;
                            assert(pal_vga_memory_effect(&regs,&addr,&latch,hosts[k],&effect));
                            for(p=0;p<4u;++p) if(selected&(1u<<p)) {
                                lo=hi=0;
                                for(b=0;b<8u;++b) {
                                    lo|=oracle_bit(mode,op,rot,set,enable,hosts[k],
                                                   masks[k],0,p,b)<<b;
                                    hi|=oracle_bit(mode,op,rot,set,enable,hosts[k],
                                                   masks[k],255,p,b)<<b;
                                }
                                if(lo==hi) {
                                    known|=1u<<p;
                                    assert(effect.bytes[p]==lo);
                                }
                            }
                            assert(effect.affected==selected && effect.known==known);
                            latch.valid=1;
                            ++cases;
                        }
    printf("PASS: VGA four write modes, independent per-bit oracle (%lu known + unknown-latch cases)\n",cases);
}
/* Fixed vectors from v0214 native failure and IBM function select.
 * Full-mask vectors distinguish all non-replace ops on both polarities. */
static void mode3_function_select(void)
{
    static const rg_u8 expected[4][4]={
        {255,0,255,0}, {0x9a,0,0xf0,0},
        {255,0x3c,255,0x67}, {0x65,0x3c,0x0f,0x67}
    };
    unsigned op,p;
    init();
    regs.gc[5]=3; regs.gc[0]=8; regs.gc[1]=7;
    regs.gc[3]=17; regs.gc[8]=255; regs.seq[2]=5;
    assert(pal_vga_memory_effect(&regs,&addr,&latch,0x56,&effect));
    assert(effect.known==5 && effect.bytes[0]==0x9a && effect.bytes[2]==0xf0);
    regs.gc[0]=5; regs.seq[2]=15;
    for(op=0;op<4u;++op) {
        regs.gc[3]=(rg_u8)(op*8u+3u);
        assert(pal_vga_memory_effect(&regs,&addr,&latch,255,&effect));
        assert(effect.affected==15 && effect.known==15);
        for(p=0;p<4u;++p) assert(effect.bytes[p]==expected[op][p]);
    }
    puts("PASS: VGA mode 3 function-select native regression and fixed AND/OR/XOR vectors");
}

static void read_modes(void)
{
    unsigned cmp,care,p,b,color,expected;
    rg_u8 v;
    init();
    for(p=0;p<4u;++p) {
        addr.read_plane=p;
        assert(pal_vga_memory_read_value(&regs,&addr,&latch,&v) && v==latch.bytes[p]);
    }
    regs.gc[5]=8;
    for(cmp=0;cmp<16u;++cmp) for(care=0;care<16u;++care) {
        regs.gc[2]=(rg_u8)cmp; regs.gc[7]=(rg_u8)care;
        expected=0;
        for(b=0;b<8u;++b) {
            color=0;
            for(p=0;p<4u;++p) color|=((latch.bytes[p]>>b)&1u)<<p;
            if((color&care)==(cmp&care)) expected|=1u<<b;
        }
        assert(pal_vga_memory_read_value(&regs,&addr,&latch,&v) && v==expected);
    }
    latch.valid=0;
    assert(!pal_vga_memory_read_value(&regs,&addr,&latch,&v));
    puts("PASS: VGA read-map and color comparison (256 compare/care combinations)");
}
static void mapping(void)
{
    PAL_VgaMemAddress a;
    init();
    regs.gc[4]=3;
    assert(pal_vga_memory_sequential(&regs,262144UL,0xa0000UL,0,&a));
    assert(a.address==0 && a.read_plane==3 && a.write_planes==15);
    assert(pal_vga_memory_sequential(&regs,1048576UL,0xaffffUL,3,&a));
    assert(a.address==262143UL);
    assert(!pal_vga_memory_sequential(&regs,1048576UL,0xa0000UL,4,&a));
    assert(!pal_vga_memory_sequential(&regs,262144UL,0xb0000UL,0,&a));
    assert(!pal_vga_memory_sequential(&regs,262144UL,0x9ffffUL,0,&a));
    assert(!pal_vga_memory_sequential(&regs,262145UL,0xa0000UL,0,&a));
    regs.seq[4]=14;
    assert(!pal_vga_memory_sequential(&regs,262144UL,0xa0000UL,0,&a));
    regs.seq[4]=2;
    assert(!pal_vga_memory_sequential(&regs,262144UL,0xa0000UL,0,&a));
    regs.seq[4]=6; regs.gc[5]=16;
    assert(!pal_vga_memory_sequential(&regs,262144UL,0xa0000UL,0,&a));
    regs.gc[5]=0; regs.gc[6]=7;
    assert(!pal_vga_memory_sequential(&regs,262144UL,0xa0000UL,0,&a));
    regs.gc[6]=5; regs.misc&=~2u;
    assert(!pal_vga_memory_sequential(&regs,262144UL,0xa0000UL,0,&a));
    puts("PASS: bounded sequential windows; chain/odd-even/mismatched apertures refused");
}
static void cpu_locations(void)
{
    PAL_VgaMemLocation loc;
    PAL_VgaMemAddress a;
    PAL_VgaCpuRoute route;
    unsigned long off;
    unsigned p;
    init();
    regs.seq[4]=3; regs.gc[5]=16; regs.gc[6]=14;
    for(p=0;p<4u;++p) {
        regs.gc[4]=(rg_u8)p;
        for(off=0;off<32768UL;++off) {
            assert(pal_vga_memory_location(&regs,262144UL,0xb8000UL+off,
                       PAL_VGA_LOCATION_ODD_ALIGNED,&loc));
            assert(loc.row==off-(off%2UL));
            assert(loc.read_plane==(p/2u)*2u+off%2UL);
            assert(loc.write_candidates==(off%2UL?10u:5u));
            assert(pal_vga_memory_route(&regs,262144UL,0xb8000UL+off,
                       PAL_VGA_LOCATION_ODD_ALIGNED,&route));
            assert(route.byte.address==loc.row && route.latch_address==off);
        }
    }
    assert(!pal_vga_memory_location(&regs,262144UL,0xc0000UL,
                       PAL_VGA_LOCATION_ODD_ALIGNED,&loc));
    assert(!pal_vga_memory_location(&regs,262144UL,0xb7fffUL,
                       PAL_VGA_LOCATION_ODD_ALIGNED,&loc));
    regs.seq[4]=14; regs.gc[5]=0x40; regs.gc[6]=5;
    for(off=0;off<65536UL;++off) {
        assert(pal_vga_memory_location(&regs,262144UL,0xa0000UL+off,
                       PAL_VGA_LOCATION_CHAIN_ALIGNED,&loc));
        assert(loc.row==off-off%4UL && loc.read_plane==off%4UL &&
               loc.write_candidates==1u<<(off%4UL));
        assert(pal_vga_memory_route(&regs,262144UL,0xa0000UL+off,
                       PAL_VGA_LOCATION_CHAIN_ALIGNED,&route));
        assert(route.byte.address==loc.row && route.latch_address==off);
        assert(pal_vga_memory_location(&regs,1048576UL,0xa0000UL+off,
                       PAL_VGA_LOCATION_CHAIN_PACKED,&loc));
        assert(loc.row==off/4UL && loc.read_plane==off%4UL);
        assert(pal_vga_memory_route(&regs,1048576UL,0xa0000UL+off,
                       PAL_VGA_LOCATION_CHAIN_PACKED,&route));
        assert(route.byte.address==loc.row && route.latch_address==loc.row);
    }
    assert(!pal_vga_memory_location(&regs,262144UL,0xb0000UL,
                       PAL_VGA_LOCATION_CHAIN_ALIGNED,&loc));
    assert(!pal_vga_memory_location(&regs,262144UL,0xa0000UL,
                       PAL_VGA_LOCATION_ODD_ALIGNED,&loc));
    assert(!pal_vga_memory_sequential(&regs,262144UL,0xa0000UL,0,&a));
    regs.misc&=~2u;
    assert(!pal_vga_memory_location(&regs,262144UL,0xa0000UL,
                       PAL_VGA_LOCATION_CHAIN_PACKED,&loc));
    puts("PASS: CPU byte/latch routing arithmetic across full windows, including independent aligned rows");
}

static void et_mapping(void)
{
    ET4K_ExtRegisters e;
    PAL_VgaMemAddress a;
    PAL_VgaCpuRoute route;
    init();
    memset(&e,0,sizeof(e)); e.valid=1; e.crtc32_37[4]=0x43; e.bank=0x32;
    assert(et4k_memory_sequential(&regs,&e,1048576UL,0xaffffUL,0,&a));
    assert(a.address==262143UL);
    assert(et4k_memory_sequential(&regs,&e,1048576UL,0xaffffUL,1,&a));
    assert(a.address==196607UL);
    assert(!et4k_memory_sequential(&regs,&e,524288UL,0xa0000UL,1,&a));
    e.bank=0x10;
    assert(et4k_memory_sequential(&regs,&e,524288UL,0xa1111UL,0,&a));
    assert(a.address==0x11111UL);
    assert(et4k_memory_sequential(&regs,&e,524288UL,0xa1111UL,1,&a));
    assert(a.address==0x1111UL);
    e.crtc32_37[4]|=0x10;
    assert(!et4k_memory_sequential(&regs,&e,524288UL,0xa0000UL,0,&a));
    e.crtc32_37[4]=0x43; e.valid=0;
    assert(!et4k_memory_sequential(&regs,&e,524288UL,0xa0000UL,0,&a));
    e.valid=1; e.bank=0; regs.seq[4]=14; regs.gc[5]=0x40;
    assert(et4k_memory_route(&regs,&e,1048576UL,0xa1237UL,&route));
    assert(route.byte.address==1165UL && route.latch_address==1165UL && route.byte.read_plane==3u);
    e.bank=1;
    assert(!et4k_memory_route(&regs,&e,1048576UL,0xa1237UL,&route));
    e.bank=0; e.crtc32_37[4]|=0x10u;
    assert(!et4k_memory_route(&regs,&e,1048576UL,0xa1237UL,&route));
    e.crtc32_37[4]=0x43; regs.seq[4]=2; regs.gc[5]=16; regs.gc[6]=14;
    assert(et4k_memory_route(&regs,&e,1048576UL,0xb8663UL,&route));
    assert(route.byte.address==1634UL && route.latch_address==1635UL);
    puts("PASS: ET4000AX independent sequential banks, zero-bank packed/odd routing and refusal");
}
/* Exhaustive address check against a linear packed-byte oracle, not
 * the production per-plane displacement equation. Keep the older
 * latch route refusing nonzero selectors. */
static void et_packed_location(void)
{
    ET4K_ExtRegisters e,bad;
    PAL_VgaMemLocation loc,sentinel;
    PAL_VgaCpuRoute route;
    PAL_VgaRegisterState r;
    unsigned b,w;
    rg_offset off,flat;
    init(); regs.seq[4]=14; regs.gc[5]=0x40;
    memset(&e,0,sizeof(e)); e.valid=1;
    e.crtc32_37[4]=0x43; e.crtc32_37[5]=0x0f; e.seq6_7[1]=0xfc;
    for(b=0;b<16u;++b) {
        w=(b+1u)&15u; e.bank=(rg_u8)((b<<4)|w);
        for(off=0;off<65536UL;++off) {
            flat=(rg_offset)b*65536UL+off;
            assert(et4k_memory_packed_location(&regs,&e,1048576UL,0xa0000UL+off,0,&loc));
            assert(loc.row==flat/4UL && loc.read_plane==flat%4UL && loc.write_candidates==(1u<<(unsigned)(flat%4UL)));
            flat=(rg_offset)w*65536UL+off;
            assert(et4k_memory_packed_location(&regs,&e,1048576UL,0xa0000UL+off,1,&loc));
            assert(loc.row==flat/4UL && loc.read_plane==flat%4UL && loc.write_candidates==(1u<<(unsigned)(flat%4UL)));
        }
    }
    /* Exercise every read/write nibble combination, independent of
     * the adjacent banks chosen by the physical sweep. */
    for(b=0;b<16u;++b) for(w=0;w<16u;++w) {
        e.bank=(rg_u8)((b<<4)|w);
        assert(et4k_memory_packed_location(&regs,&e,1048576UL,0xaffffUL,0,&loc) && loc.row==b*16384UL+16383UL);
        assert(et4k_memory_packed_location(&regs,&e,1048576UL,0xa0000UL,1,&loc) && loc.row==w*16384UL);
    }
    e.bank=0xf5; sentinel.row=123; sentinel.read_plane=2; sentinel.write_candidates=4;
    loc=sentinel;
    assert(!et4k_memory_packed_location(&regs,&e,262144UL,0xa0000UL,1,&loc));
    assert(!et4k_memory_packed_location(&regs,&e,524288UL,0xa0000UL,0,&loc));
    assert(!et4k_memory_packed_location(&regs,&e,1048576UL,0x9ffffUL,1,&loc));
    assert(!et4k_memory_packed_location(&regs,&e,1048576UL,0xb0000UL,0,&loc));
    bad=e; bad.valid=0;
    assert(!et4k_memory_packed_location(&regs,&bad,1048576UL,0xa0000UL,1,&loc));
    bad=e; bad.crtc32_37[4]^=0x10;
    assert(!et4k_memory_packed_location(&regs,&bad,1048576UL,0xa0000UL,1,&loc));
    bad=e; bad.crtc32_37[5]^=1;
    assert(!et4k_memory_packed_location(&regs,&bad,1048576UL,0xa0000UL,1,&loc));
    bad=e; bad.seq6_7[0]^=1;
    assert(!et4k_memory_packed_location(&regs,&bad,1048576UL,0xa0000UL,1,&loc));
    bad=e; bad.seq6_7[1]^=1;
    assert(!et4k_memory_packed_location(&regs,&bad,1048576UL,0xa0000UL,1,&loc));
    bad=e; bad.attr16^=1;
    assert(!et4k_memory_packed_location(&regs,&bad,1048576UL,0xa0000UL,1,&loc));
    r=regs; r.seq[4]=6;
    assert(!et4k_memory_packed_location(&r,&e,1048576UL,0xa0000UL,1,&loc));
    r=regs; r.gc[5]|=8u;
    assert(!et4k_memory_packed_location(&r,&e,1048576UL,0xa0000UL,0,&loc));
    r=regs; r.gc[5]|=1u;
    assert(!et4k_memory_packed_location(&r,&e,1048576UL,0xa0000UL,1,&loc));
    r=regs; r.seq[2]=7;
    assert(!et4k_memory_packed_location(&r,&e,1048576UL,0xa0000UL,1,&loc));
    r=regs; r.gc[8]=127;
    assert(!et4k_memory_packed_location(&r,&e,1048576UL,0xa0000UL,1,&loc));
    r=regs; r.gc[1]=1;
    assert(!et4k_memory_packed_location(&r,&e,1048576UL,0xa0000UL,1,&loc));
    r=regs; r.gc[3]=8;
    assert(!et4k_memory_packed_location(&r,&e,1048576UL,0xa0000UL,1,&loc));
    assert(loc.row==sentinel.row && loc.read_plane==sentinel.read_plane && loc.write_candidates==sentinel.write_candidates);
    assert(!et4k_memory_route(&regs,&e,1048576UL,0xa0000UL,&route));
    puts("PASS: native-qualified ET4K packed byte locations, exhaustive 1MiB read/write endpoints and interiors, distinct nibble pairs, strict profile and no latch inference");
}
static void provenance(void)
{
    PAL_VgaScratchShadow scratch;
    rg_u8 initial[4]={1,2,3,4};
    init();
    pal_vga_scratch_reset(&scratch,addr.address);
    pal_vga_scratch_observe(&scratch,addr.address,15,15,initial);
    regs.seq[2]=5; latch.valid=0;
    assert(pal_vga_memory_observe_write(&scratch,&regs,&addr,&latch,0x77));
    assert(scratch.known==15 && scratch.bytes[0]==0x77 && scratch.bytes[1]==2 &&
           scratch.bytes[2]==0x77 && scratch.bytes[3]==4);
    regs.gc[5]=1; ++addr.address;
    assert(pal_vga_memory_observe_write(&scratch,&regs,&addr,&latch,0));
    assert(scratch.known==15); /* unrelated location */
    --addr.address;
    assert(pal_vga_memory_observe_write(&scratch,&regs,&addr,&latch,0));
    assert(scratch.known==10);
    /* Mask zero still WRITES the prior latch, not destination byte! */
    regs.gc[5]=0; regs.gc[8]=0; latch.valid=1;
    assert(pal_vga_memory_observe_write(&scratch,&regs,&addr,&latch,0));
    assert(scratch.known==15 && scratch.bytes[0]==0x9a && scratch.bytes[2]==0xf0);
    regs.gc[8]=255; regs.gc[3]=8; latch.valid=0;
    assert(pal_vga_memory_effect(&regs,&addr,&latch,0,&effect));
    assert(effect.affected==5 && effect.known==5 && effect.bytes[0]==0 && effect.bytes[2]==0);
    regs.gc[3]=16;
    assert(pal_vga_memory_effect(&regs,&addr,&latch,255,&effect));
    assert(effect.known==5 && effect.bytes[0]==255);
    assert(!pal_vga_memory_observe_write(&scratch,&regs,NULL,&latch,0));
    assert(!scratch.known);
    puts("PASS: authoritative scratch updates, unknown latches, unrelated writes, invalidation");
}

#define CAP 1048576UL
static rg_u8 stores[2][CAP];
typedef struct Backing {
    unsigned id, reads, writes, fail_read, fail_write;
} Backing;
static Backing backend[2];
static RG_VideoStore store[2];
static PAL_VgaContextImage image[2];
static PAL_VgaContextIo binding;

static int read_byte(void *cookie,rg_offset off,rg_u8 *out,unsigned n)
{
    Backing *b=cookie;
    assert(n==1 && off<CAP);
    ++b->reads;
    if(b->fail_read==b->reads) return 0;
    *out=stores[b->id][off];
    return 1;
}
static int write_byte(void *cookie,rg_offset off,const rg_u8 *in,unsigned n)
{
    Backing *b=cookie;
    assert(n==1 && off<CAP);
    ++b->writes;
    if(b->fail_write==b->writes) return 0;
    stores[b->id][off]=*in;
    return 1;
}
static void virtual_store(void)
{
    unsigned i,p,reads,writes;
    rg_offset size=CAP/4UL,source=65535UL,destination=262143UL;
    rg_u8 v;
    PAL_VgaScratchShadow scratch;
    init();
    memset(backend,0,sizeof(backend)); memset(image,0,sizeof(image));
    memset(stores,0,sizeof(stores)); memset(&binding,0,sizeof(binding));
    binding.capacity=CAP;
    for(i=0;i<2u;++i) {
        backend[i].id=i; store[i].cookie=&backend[i]; store[i].capacity=CAP;
        store[i].read=read_byte; store[i].write=write_byte;
        image[i].binding=&binding; image[i].store=&store[i]; image[i].valid=1;
        image[i].regs=regs; image[i].latches=latch;
        for(p=0;p<4u;++p) {
            stores[i][p*size+source]=(rg_u8)(p*53u+i*7u);
            stores[i][p*size+destination]=(rg_u8)(255u-p*17u-i);
        }
    }
    addr.address=source; addr.read_plane=2;
    assert(pal_vga_virtual_read(&image[0],&addr,&v) && v==106u);
    assert(backend[0].reads==4 && image[0].latches.bytes[3]==159u);
    /* Mode 1 copies read latches from a DIFFERENT address/bank. */
    addr.address=destination;
    image[0].regs.gc[5]=1; image[0].regs.seq[2]=13;
    assert(pal_vga_virtual_write(&image[0],&addr,0xff));
    assert(backend[0].reads==4 && backend[0].writes==3);
    assert(stores[0][destination]==0 && stores[0][size+destination]==238 &&
           stores[0][2*size+destination]==106 && stores[0][3*size+destination]==159);
    assert(image[0].latches.bytes[1]==53 && stores[1][destination]==254);
    /* Restoring context seeds scratch directly from modified backing. */
    assert(pal_vga_scratch_from_store(&scratch,&store[0],destination));
    assert(scratch.bytes[2]==106 && scratch.bytes[1]==238);
    reads=backend[0].reads; writes=backend[0].writes;
    addr.address=size;
    assert(!pal_vga_virtual_write(&image[0],&addr,0) && !pal_vga_virtual_read(&image[0],&addr,&v));
    addr.address=destination; image[0].latches.valid=0;
    assert(!pal_vga_virtual_write(&image[0],&addr,0));
    assert(backend[0].reads==reads && backend[0].writes==writes);
    image[0].latches.valid=1; backend[0].fail_write=writes+2;
    assert(!pal_vga_virtual_write(&image[0],&addr,0));
    assert(!image[0].valid && !image[0].latches.valid && image[1].valid);
    assert(!pal_vga_virtual_read(&image[0],&addr,&v));
    backend[1].fail_read=3;
    assert(!pal_vga_virtual_read(&image[1],&addr,&v));
    assert(!image[1].valid && !image[1].latches.valid);
    puts("PASS: isolated virtual stores, cross-window latch copy, no hidden reads, backing faults invalidate image");
}
static void routed_store(void)
{
    PAL_VgaCpuRoute route;
    PAL_VgaContextImage *s=&image[0];
    unsigned p,i,reads,writes;
    rg_offset size=CAP/4UL;
    rg_u8 got=0,prior[4],expected;
    init();
    memset(backend,0,sizeof(backend)); memset(image,0,sizeof(image));
    memset(stores,0,sizeof(stores)); memset(&binding,0,sizeof(binding));
    binding.capacity=CAP;
    for(i=0;i<2u;++i) {
        backend[i].id=i; store[i].cookie=&backend[i]; store[i].capacity=CAP;
        store[i].read=read_byte; store[i].write=write_byte;
        image[i].binding=&binding; image[i].store=&store[i]; image[i].valid=1;
        image[i].regs=regs; image[i].latches=latch;
    }
    s->regs.seq[4]=14; s->regs.gc[5]=0x40;
    assert(pal_vga_memory_route(&s->regs,CAP,0xa1237UL,
                               PAL_VGA_LOCATION_CHAIN_ALIGNED,&route));
    for(p=0;p<4u;++p) {
        stores[0][p*size+0x1234UL]=(rg_u8)(0x60u+p);
        stores[0][p*size+0x1237UL]=(rg_u8)(0x90u+p);
        prior[p]=(rg_u8)(0x90u+p);
    }
    assert(pal_vga_virtual_routed_read(s,&route,&got) && got==0x63u);
    assert(!memcmp(s->latches.bytes,prior,4u) && backend[0].reads==5);
    assert(pal_vga_virtual_routed_write(s,&route,0xaau));
    assert(stores[0][3*size+0x1234UL]==0xaau && stores[0][3*size+0x1237UL]==0x93u);
    assert(backend[0].reads==5 && backend[0].writes==1 && !memcmp(s->latches.bytes,prior,4u));
    assert(!backend[1].reads && !backend[1].writes);
    /* Packed route returns from same row in four backing reads. */
    assert(pal_vga_memory_route(&s->regs,CAP,0xa1237UL,
                               PAL_VGA_LOCATION_CHAIN_PACKED,&route));
    stores[0][3*size+1165UL]=0x42;
    assert(pal_vga_virtual_routed_read(s,&route,&got) && got==0x42 && backend[0].reads==9);
    /* Odd/even upper plane selection, both odd lanes but distinct latch row. */
    s->regs.seq[4]=2; s->regs.gc[5]=16; s->regs.gc[6]=14; s->regs.gc[4]=2;
    assert(pal_vga_memory_route(&s->regs,CAP,0xb8663UL,
                               PAL_VGA_LOCATION_ODD_ALIGNED,&route));
    expected=0x5b; stores[0][3*size+1634UL]=expected;
    for(p=0;p<4u;++p) prior[p]=stores[0][p*size+1635UL]=(rg_u8)(p+0x22u);
    assert(pal_vga_virtual_routed_read(s,&route,&got) && got==expected);
    assert(!memcmp(s->latches.bytes,prior,4u) && backend[0].reads==14);
    assert(pal_vga_virtual_routed_write(s,&route,0x8du));
    assert(stores[0][size+1634UL]==0x8d && stores[0][3*size+1634UL]==0x8d);
    assert(backend[0].writes==3 && !memcmp(s->latches.bytes,prior,4u));
    reads=backend[0].reads; writes=backend[0].writes;
    s->regs.gc[5]|=8u;
    assert(!pal_vga_virtual_routed_read(s,&route,&got));
    s->regs.gc[5]=17;
    assert(!pal_vga_virtual_routed_write(s,&route,1));
    s->regs.gc[5]=16; s->regs.gc[8]=0x7f;
    assert(!pal_vga_virtual_routed_write(s,&route,1));
    s->regs.gc[8]=255; s->regs.gc[3]=8;
    assert(!pal_vga_virtual_routed_write(s,&route,1));
    s->regs.gc[3]=0; s->regs.gc[1]=2;
    assert(!pal_vga_virtual_routed_write(s,&route,1));
    s->regs.gc[1]=0;
    assert(backend[0].reads==reads && backend[0].writes==writes && s->valid);
    route.latch_address=size;
    assert(!pal_vga_virtual_routed_read(s,&route,&got));
    assert(!pal_vga_virtual_routed_write(s,&route,1));
    route.latch_address=1635;
    /* Fifth (return-byte) read fails: no publication, revoke image. */
    got=0xee; backend[0].fail_read=reads+5;
    assert(!pal_vga_virtual_routed_read(s,&route,&got));
    assert(got==0xee && !s->valid && !s->latches.valid && image[1].valid);
    puts("PASS: split-row routed guest reads, ordinary plane writes, unsupported ops and fifth-read fault");
}
int main(void)
{
    pipeline(); mode3_function_select(); read_modes(); mapping(); cpu_locations(); et_mapping(); et_packed_location(); provenance(); virtual_store(); routed_store();
    return 0;
}
