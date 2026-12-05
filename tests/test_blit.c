#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rgfx.h"
#include "sim_bank.h"
#define W 640
#define H 480
#define N (W*H)
static rg_u8 actual[N], expected[N], snapshot[N], other[N];
static unsigned long seed = 0x1234UL;
static unsigned rnd(void) { seed = seed * 1664525UL + 1013904223UL; return (unsigned)(seed >> 16); }
static rg_u8 reference_rop(rg_u8 s, rg_u8 d, unsigned rop)
{
    unsigned bit, out = 0;
    for (bit = 0; bit < 8; ++bit)
        if ((rop >> ((((s >> bit) & 1U) << 1) | ((d >> bit) & 1U))) & 1U)
            out |= 1U << bit;
    return (rg_u8)out;
}
static void reference(int dx, int dy, int sx, int sy, int w, int h, unsigned rop, int separate)
{
    long x, y, tx, ty, ux, uy;
    const rg_u8 *source = separate ? other : snapshot;
    for (y=0; y<h; ++y) for (x=0; x<w; ++x) {
        tx = (long)dx+x; ty = (long)dy+y;
        ux = (long)sx+x; uy = (long)sy+y;
        if (tx>=0 && tx<W && ty>=0 && ty<H &&
            ux>=0 && ux<W && uy>=0 && uy<H) {
            unsigned long dest = (unsigned long)ty*W+(unsigned long)tx;
            unsigned long src = (unsigned long)uy*W+(unsigned long)ux;
            expected[dest] = reference_rop(source[src], expected[dest], rop);
        }
    }
}
static int run_case(RG_Device *a, RG_Device *source, int dx, int dy,
                    int sx, int sy, int w, int h, unsigned rop, int separate)
{
    static unsigned long count = 0;
    memcpy(snapshot, expected, N);
    reference(dx,dy,sx,sy,w,h,rop,separate);
    a->ops.blit(a,source,dx,dy,sx,sy,w,h,rop);
    ++count;
    if (memcmp(actual,expected,N)) {
        unsigned long i;
        for (i=0;i<N;++i) if (actual[i]!=expected[i]) break;
        fprintf(stderr,"FAIL case %lu rop=%u separate=%d dx=%d dy=%d sx=%d sy=%d w=%d h=%d offset=%lu got=%u expected=%u\n",
            count,rop,separate,dx,dy,sx,sy,w,h,i,(unsigned)actual[i],(unsigned)expected[i]);
        return 0;
    }
    return 1;
}
/* Padded rows, all storage combinations and observable I/O counts. */
#define PW 19
#define PH 11
#define PS 24
#define PN (PS*PH)
typedef struct CountedBytes {
    rg_u8 data[PN];
    unsigned reads, writes;
} CountedBytes;
static rg_u8 counted_read(void *ctx, rg_offset off)
{
    CountedBytes *b=(CountedBytes *)ctx;
    ++b->reads;
    return b->data[off];
}
static void counted_write(void *ctx, rg_offset off, rg_u8 value)
{
    CountedBytes *b=(CountedBytes *)ctx;
    ++b->writes;
    b->data[off]=value;
}
static int row_tests(void)
{
    RG_Device d,s;
    RG_VramOps io;
    CountedBytes db,sb;
    rg_u8 want[PN], before[PN];
    unsigned mode,rop,i,x,y,same;
    io.read_byte=counted_read; io.write_byte=counted_write;
    for (mode=0;mode<4;++mode) for (rop=0;rop<16;++rop) {
        for (i=0;i<PN;++i) {
            db.data[i]=(rg_u8)(i*29u+7u);
            sb.data[i]=(rg_u8)(i*17u+11u);
        }
        memcpy(want,db.data,PN);
        db.reads=db.writes=sb.reads=sb.writes=0;
        if (mode&1u) {
            if (!rg_init_vram(&d,PW,PH,PS,PN,RG_FMT_INDEX8,io,&db)) return 0;
        } else if (!rg_init(&d,db.data,PW,PH,PS,PN,RG_FMT_INDEX8)) return 0;
        if (mode&2u) {
            if (!rg_init_vram(&s,PW,PH,PS,PN,RG_FMT_INDEX8,io,&sb)) return 0;
        } else if (!rg_init(&s,sb.data,PW,PH,PS,PN,RG_FMT_INDEX8)) return 0;
        for (y=0;y<5;++y) for (x=0;x<12;++x)
            want[(y+3)*PS+x+4]=reference_rop(sb.data[(y+1)*PS+x+2],want[(y+3)*PS+x+4],rop);
        rg_software_blit(&d,&s,4,3,2,1,12,5,rop);
        if (memcmp(want,db.data,PN)) return 0;
        if ((mode&1u) && db.writes!=(rop==10u?0u:60u)) return 0;
        if ((mode&1u) && db.reads!=((rop!=10u && (rop&5u)!=((rop>>1)&5u))?60u:0u)) return 0;
        if ((mode&2u) && sb.reads!=(((rop&3u)!=(rop>>2))?60u:0u)) return 0;
        if (sb.writes) return 0;
    }
    /* Flat memmove as well as callback rows: horizontal and vertical
     * overlapping copies in both directions, with padding untouched. */
    for (mode=0;mode<2;++mode) for (same=0;same<4;++same) {
        unsigned dx=same==0?5u:1u, sx=same==1?5u:1u;
        unsigned dy=same==2?4u:1u, sy=same==3?4u:1u;
        for (i=0;i<PN;++i) db.data[i]=(rg_u8)(i*31u+9u);
        memcpy(before,db.data,PN); memcpy(want,before,PN);
        if (mode) {
            if (!rg_init_vram(&d,PW,PH,PS,PN,RG_FMT_INDEX8,io,&db)) return 0;
        } else if (!rg_init(&d,db.data,PW,PH,PS,PN,RG_FMT_INDEX8)) return 0;
        for (y=0;y<6;++y) for (x=0;x<12;++x)
            want[(dy+y)*PS+dx+x]=before[(sy+y)*PS+sx+x];
        rg_software_blit(&d,&d,(int)dx,(int)dy,(int)sx,(int)sy,12,6,RG_ROP_COPY);
        if (memcmp(want,db.data,PN)) return 0;
    }
    puts("PASS: 72 padded INDEX8 row cases, flat/callback combinations, overlap, exact I/O counts");
    return 1;
}
/* Independent byte oracle for every byte-aligned format. Full padded
 * buffers are compared, not just decoded pixels (including unused bits). */
#define BW 19
#define BH 11
#define BC (BW*4+5)*BH
static unsigned long block_reads,block_writes,scalar_reads,scalar_writes;
static void test_read_block(void *ctx,rg_offset off,rg_u8 *p,unsigned n)
{
    PAL_BankSim *b=(PAL_BankSim *)ctx;
    if (!n || n>128u || off>=b->size || n>b->size-off) abort();
    ++block_reads; memcpy(p,b->backing+off,n);
}
static void test_write_block(void *ctx,rg_offset off,const rg_u8 *p,unsigned n)
{
    PAL_BankSim *b=(PAL_BankSim *)ctx;
    if (!n || n>128u || off>=b->size || n>b->size-off) abort();
    ++block_writes; memcpy(b->backing+off,p,n);
}
static rg_u8 test_scalar_read(void *ctx,rg_offset off)
{ ++scalar_reads; return pal_bank_read(ctx,off); }
static void test_scalar_write(void *ctx,rg_offset off,rg_u8 p)
{ ++scalar_writes; pal_bank_write(ctx,off,p); }
static int byte_rows(int blocks)
{
    static const int cases[][6] = {
        {4,3,2,1,12,5}, {5,1,1,1,12,6}, {1,1,5,1,12,6},
        {1,4,1,1,12,6}, {1,1,1,4,12,6}, {-2,-1,1,2,19,11},
        {2,1,-3,-2,19,11}, {20,0,0,0,5,5}, {0,0,0,0,19,11},
        {3,4,2,3,30,20}
    };
    RG_Device d,s;
    RG_VramOps io;
    /* CountedBytes in the existing test is too small for 32bpp. Use
     * the bank simulator for these full-buffer differential cases. */
    PAL_BankSim db,sb;
    rg_u8 a[BC], b[BC], before[BC], want[BC];
    unsigned f,mode,rop,c,i,bytes,stride,cap,count=0;
    int same,x,y,dx,dy,sx,sy,w,h,tx,ty,ux,uy;
    io.read_byte=test_scalar_read; io.write_byte=test_scalar_write;
    block_reads=block_writes=scalar_reads=scalar_writes=0;
    for(f=RG_FMT_INDEX8;f<=RG_FMT_ARGB8888;++f) {
        bytes=rg_pixel_bits((RG_PixelFormat)f)/8u;
        stride=BW*bytes+5u; cap=stride*BH;
        for(mode=0;mode<6;++mode) for(rop=0;rop<16;++rop)
        for(c=0;c<sizeof cases/sizeof cases[0];++c) {
            same=mode>=4;
            for(i=0;i<cap;++i) { a[i]=(rg_u8)(i*29u+7u); b[i]=(rg_u8)(i*17u+11u); }
            memcpy(before,a,cap); memcpy(want,a,cap);
            pal_bank_init(&db,a,cap); pal_bank_init(&sb,b,cap);
            if(mode&1u) {
                if(!rg_init_vram(&d,BW,BH,stride,cap,(RG_PixelFormat)f,io,&db)) return 0;
            } else if(!rg_init(&d,a,BW,BH,stride,cap,(RG_PixelFormat)f)) return 0;
            if(mode&2u) {
                if(!rg_init_vram(&s,BW,BH,stride,cap,(RG_PixelFormat)f,io,&sb)) return 0;
            } else if(!rg_init(&s,b,BW,BH,stride,cap,(RG_PixelFormat)f)) return 0;
            if (blocks && (mode&1u)) { d.read_block=test_read_block; d.write_block=test_write_block; }
            if (blocks && (mode&2u)) { s.read_block=test_read_block; s.write_block=test_write_block; }
            dx=cases[c][0]; dy=cases[c][1]; sx=cases[c][2]; sy=cases[c][3];
            w=cases[c][4]; h=cases[c][5];
            for(y=0;y<h;++y) for(x=0;x<w;++x) {
                tx=dx+x; ty=dy+y; ux=sx+x; uy=sy+y;
                if(tx<0 || tx>=BW || ty<0 || ty>=BH ||
                   ux<0 || ux>=BW || uy<0 || uy>=BH) continue;
                for(i=0;i<bytes;++i) {
                    unsigned dest=(unsigned)ty*stride+(unsigned)tx*bytes+i;
                    unsigned source=(unsigned)uy*stride+(unsigned)ux*bytes+i;
                    want[dest]=reference_rop((same?before:b)[source],before[dest],rop);
                }
            }
            rg_software_blit(&d,same?&d:&s,dx,dy,sx,sy,w,h,rop);
            if(memcmp(a,want,cap)) {
                fprintf(stderr,"FAIL byte row format=%u mode=%u rop=%u case=%u\n",f,mode,rop,c);
                return 0;
            }
            ++count;
        }
    }
    if (blocks && (!block_reads || !block_writes || scalar_reads || scalar_writes)) return 0;
    printf("PASS: %u byte-row cases (%s), seven formats, all ROPs, clipping, overlap and storage routes\n",count,blocks?"block":"legacy");
    return 1;
}
/* Bitwise snapshot oracle for all packed alignment combinations.
 * Exercise same-device overlap both directions and distinct buffers,
 * also at clipped, odd-width boundaries. Full padding compared. */
static int packed_rows(void)
{
    RG_Device d,s;
    RG_VramOps io;
    PAL_BankSim db,sb;
    rg_u8 a[BC],b[BC],before[BC],want[BC];
    unsigned f,bits,per,mask,stride,cap,mode,rop,i,j,k,case_no,count=0;
    int dx,sx,dy,sy,x,y,w,h,tx,ty,ux,uy,same;
    io.read_byte=test_scalar_read; io.write_byte=test_scalar_write;
    block_reads=block_writes=scalar_reads=scalar_writes=0;
    for(f=RG_FMT_INDEX1;f<=RG_FMT_INDEX4;++f) {
        bits=rg_pixel_bits((RG_PixelFormat)f);
        per=8u/bits; mask=(1u<<bits)-1u;
        stride=(BW+per-1u)/per+5u; cap=stride*BH;
        for(mode=0;mode<6;++mode) for(rop=0;rop<16u;++rop)
        for(case_no=0;case_no<4u;++case_no)
        for(j=0;j<per;++j) for(k=0;k<per;++k) {
            same=mode>=4u;
            for(i=0;i<cap;++i) { a[i]=(rg_u8)(i*39u+7u); b[i]=(rg_u8)(i*17u+11u); }
            memcpy(before,a,cap); memcpy(want,a,cap);
            pal_bank_init(&db,a,cap); pal_bank_init(&sb,b,cap);
            if(mode&1u) {
                if(!rg_init_vram(&d,BW,BH,stride,cap,(RG_PixelFormat)f,io,&db)) return 0;
                d.read_block=test_read_block; d.write_block=test_write_block;
            } else if(!rg_init(&d,a,BW,BH,stride,cap,(RG_PixelFormat)f)) return 0;
            if(mode&2u) {
                if(!rg_init_vram(&s,BW,BH,stride,cap,(RG_PixelFormat)f,io,&sb)) return 0;
                s.read_block=test_read_block; s.write_block=test_write_block;
            } else if(!rg_init(&s,b,BW,BH,stride,cap,(RG_PixelFormat)f)) return 0;
            dx=(int)j; sx=(int)k; dy=sy=1; w=BW; h=5;
            if(case_no==1u) { dx+=(int)per; sx-=(int)per; }
            if(case_no==2u) { dx-=(int)per; sy=3; }
            if(case_no==3u) { dy=4; sx+=(int)per; }
            for(y=0;y<h;++y) for(x=0;x<w;++x) {
                unsigned dest,source,ds,ss,v;
                tx=dx+x; ty=dy+y; ux=sx+x; uy=sy+y;
                if(tx<0 || tx>=BW || ty<0 || ty>=BH ||
                   ux<0 || ux>=BW || uy<0 || uy>=BH) continue;
                dest=(unsigned)ty*stride+(unsigned)tx/per;
                source=(unsigned)uy*stride+(unsigned)ux/per;
                ds=(per-1u-(unsigned)tx%per)*bits;
                ss=(per-1u-(unsigned)ux%per)*bits;
                v=reference_rop((rg_u8)(((same?before:b)[source]>>ss)&mask),
                                (rg_u8)((before[dest]>>ds)&mask),rop)&mask;
                want[dest]=(rg_u8)((want[dest]&~(mask<<ds))|(v<<ds));
            }
            rg_software_blit(&d,same?&d:&s,dx,dy,sx,sy,w,h,rop);
            if(memcmp(a,want,cap)) {
                fprintf(stderr,"FAIL packed format=%u mode=%u rop=%u case=%u align=%u/%u\n",f,mode,rop,case_no,j,k);
                return 0;
            }
            ++count;
        }
    }
    if(!block_reads || !block_writes || !scalar_reads || !scalar_writes) return 0;
    printf("PASS: %u packed row cases, all ROPs/alignments, clipping, overlap, block/scalar and padding\n",count);
    return 1;
}

/* Wide, misaligned 4bpp overlapping copies span multiple chunks.
 * Verify source snapshot order, both directions, every ROP, and that
 * interior access is block-based even at nonmatching bit alignment. */
static int shifted_wide(void)
{
    RG_Device d;
    RG_VramOps io;
    PAL_BankSim bank;
    unsigned i,x,dx,sx,rop,dir,ds,ss,v;
    const unsigned width=639u, stride=324u;
    io.read_byte=test_scalar_read; io.write_byte=test_scalar_write;
    pal_bank_init(&bank,actual,stride);
    if(!rg_init_vram(&d,width,1,stride,stride,RG_FMT_INDEX4,io,&bank)) return 0;
    d.read_block=test_read_block; d.write_block=test_write_block;
    for(dir=0;dir<2u;++dir) for(rop=0;rop<16u;++rop) {
        dx=dir?1u:0u; sx=dir?0u:1u;
        for(i=0;i<stride;++i) actual[i]=(rg_u8)(i*39u+17u);
        memcpy(snapshot,actual,stride); memcpy(expected,actual,stride);
        for(x=0;x<638u;++x) {
            ds=4u*(1u-((dx+x)&1u)); ss=4u*(1u-((sx+x)&1u));
            v=reference_rop((rg_u8)((snapshot[(sx+x)/2u]>>ss)&15u),
                    (rg_u8)((snapshot[(dx+x)/2u]>>ds)&15u),rop)&15u;
            expected[(dx+x)/2u]=(rg_u8)((expected[(dx+x)/2u]&~(15u<<ds))|(v<<ds));
        }
        block_reads=block_writes=scalar_reads=scalar_writes=0;
        rg_software_blit(&d,&d,(int)dx,0,(int)sx,0,638,1,rop);
        if(memcmp(expected,actual,stride)) return 0;
        if(rop==RG_ROP_COPY &&
           (block_reads!=3u || block_writes!=3u ||
            scalar_reads>4u || scalar_writes>2u)) return 0;
    }
    puts("PASS: 32 multi-chunk shifted planar-width overlap ROPs, 3 block reads/writes per COPY");
    return 1;
}

/* A legal Win16 coordinate width can require more than 64KiB of
 * storage in one 32bpp row. Never truncate the byte count to WORD. */
static int wide_row(int blocks)
{
    RG_Device d;
    RG_VramOps io;
    PAL_BankSim bank;
    unsigned long i;
    const unsigned width=20000u;
    const rg_offset count=80000UL;
    io.read_byte=pal_bank_read; io.write_byte=pal_bank_write;
    for(i=0;i<count;++i) actual[i]=(rg_u8)(i*31UL+9UL);
    memcpy(snapshot,actual,(size_t)count);
    pal_bank_init(&bank,actual,count);
    if(!rg_init_vram(&d,width,1,count,count,RG_FMT_ARGB8888,io,&bank)) return 0;
    if (blocks) { d.read_block=test_read_block; d.write_block=test_write_block; }
    block_reads=block_writes=0;
    rg_software_blit(&d,&d,1,0,0,0,(int)width-1,1,RG_ROP_COPY);
    if(memcmp(actual,snapshot,4) || memcmp(actual+4,snapshot,(size_t)count-4)) return 0;
    rg_software_blit(&d,&d,0,0,1,0,(int)width-1,1,RG_ROP_COPY);
    if(memcmp(actual,snapshot,(size_t)count-4)) return 0;
    if (blocks && (block_reads!=1250UL || block_writes!=1250UL)) return 0;
    printf("PASS: 80000-byte %s row, reverse and forward overlapping copy across 64KiB\n",blocks?"block":"callback");
    return 1;
}
/* Exact transfer counts for a Paint-sized rectangle, plus a partially
 * opted-in provider that must take the old scalar fallback. */
static int drag_block(void)
{
    RG_Device d,s;
    PAL_BankSim db,sb;
    RG_VramOps io;
    rg_offset i;
    io.read_byte=test_scalar_read; io.write_byte=test_scalar_write;
    for(i=0;i<90000UL;++i) other[i]=(rg_u8)(i*13UL+5UL);
    memset(actual,0,90000u);
    pal_bank_init(&db,actual,90000UL); pal_bank_init(&sb,other,90000UL);
    if (!rg_init_vram(&d,300,300,300,90000UL,RG_FMT_INDEX8,io,&db) ||
        !rg_init_vram(&s,300,300,300,90000UL,RG_FMT_INDEX8,io,&sb)) return 0;
    d.read_block=test_read_block; d.write_block=test_write_block;
    s.read_block=test_read_block; s.write_block=test_write_block;
    block_reads=block_writes=scalar_reads=scalar_writes=0;
    rg_software_blit(&d,&s,0,0,0,0,300,300,RG_ROP_COPY);
    if (memcmp(actual,other,90000u) || block_reads!=900UL ||
        block_writes!=900UL || scalar_reads || scalar_writes) return 0;
    s.read_block=0;
    rg_software_blit(&d,&s,0,0,0,0,300,300,RG_ROP_XOR);
    for(i=0;i<90000UL;++i) if (actual[i]) return 0;
    if (block_reads!=900UL || block_writes!=900UL || scalar_reads!=180000UL ||
        scalar_writes!=90000UL) return 0;
    puts("PASS: 300x300 COPY uses 900 read and 900 write blocks, zero scalar calls; incomplete provider falls back");
    return 1;
}
int main(void)
{
    RG_Device dst, src;
    PAL_BankSim bank;
    RG_VramOps access;
    unsigned long i;
    unsigned rop, k;
    for (i=0;i<N;++i) { actual[i]=(rg_u8)rnd(); other[i]=(rg_u8)rnd(); }
    memcpy(expected, actual, N);
    pal_bank_init(&bank,actual,N);
    access.read_byte=pal_bank_read; access.write_byte=pal_bank_write;
    if (!rg_init_vram(&dst, W, H, W, (rg_offset)W * H, RG_FMT_INDEX8, access, &bank) || !rg_init(&src, other, W, H, W, (rg_offset)W * H, RG_FMT_INDEX8)) return 1;
    for (rop=0;rop<16;++rop) {
        if (!run_case(&dst,&dst,0,103,0,101,640,80,rop,0)) return 2;
        if (!run_case(&dst,&dst,20,100,0,100,600,65,rop,0)) return 3;
        if (!run_case(&dst,&dst,0,100,20,100,600,65,rop,0)) return 4;
        if (!run_case(&dst,&dst,-20,-10,0,0,150,200,rop,0)) return 5;
        if (!run_case(&dst,&dst,0,0,0,0,640,480,rop,0)) return 6;
        if (!run_case(&dst,&src,100,102,0,0,500,140,rop,1)) return 7;
    }
    for (k=0;k<250;++k) {
        int dx=(int)(rnd()%760)-60, dy=(int)(rnd()%590)-55;
        int sx=(int)(rnd()%760)-60, sy=(int)(rnd()%590)-55;
        int w=(int)(rnd()%175)+1, h=(int)(rnd()%125)+1;
        int separate=(int)(k%3 == 0);
        if (!run_case(&dst,separate ? &src : &dst,dx,dy,sx,sy,w,h,k%16,separate)) return 8;
    }
    if (bank.switch_count == 0) return 9;
    if (!row_tests() || !byte_rows(0) || !byte_rows(1) || !packed_rows() || !shifted_wide() || !wide_row(0) || !wide_row(1) || !drag_block()) return 10;
    printf("PASS: 346 BitBlt cases (all 16 ROPs, overlap, clipping, cross-bank, cross-device); bank switches=%lu\n",bank.switch_count);
    return 0;
}
