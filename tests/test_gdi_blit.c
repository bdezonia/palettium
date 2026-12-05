#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "rg_gdi_blit.h"
#include "rg_gdi_rop.h"

#define W 39
#define H 17
static unsigned char a[W*H], b[W*H], backup[W*H];
static RG_Device da, db;
static int intercepts;
static void counted(RG_Device *dst, RG_Device *src, int dx,int dy,int sx,int sy,
                    int w,int h,unsigned rop)
{
    ++intercepts;
    rg_software_blit(dst,src,dx,dy,sx,sy,w,h,rop);
}
static void counted_fill(RG_Device *dst,int x,int y,int w,int h,rg_pixel color)
{
    ++intercepts;
    rg_software_fill(dst,x,y,w,h,color);
}
static void seed(void)
{
    unsigned i;
    for(i=0;i<sizeof(a);++i) { a[i]=(unsigned char)((i*53U+7U)&255U); b[i]=a[i]; }
    assert(rg_init(&da, a, W, H, W, (rg_offset)W * H, RG_FMT_INDEX8));
    assert(rg_init(&db, b, W, H, W, (rg_offset)W * H, RG_FMT_INDEX8));
}
static void reference(int dx,int dy,int sx,int sy,int ww,int hh,unsigned rop3)
{
    int x,y;
    unsigned char d,s;
    memcpy(backup,b,sizeof(b));
    for(y=0;y<hh;++y) for(x=0;x<ww;++x) {
        int tx=dx+x,ty=dy+y,ux=sx+x,uy=sy+y;
        if(tx<0||ty<0||ux<0||uy<0||tx>=W||ty>=H||ux>=W||uy>=H)continue;
        d=backup[ty*W+tx]; s=backup[uy*W+ux];
        b[ty*W+tx]=rg_gdi_rop3_byte(rop3,0,s,d);
    }
}
/* Independent bitwise oracle, not the implementation's truth evaluator. */
static unsigned oracle(unsigned code,unsigned p,unsigned s,unsigned d)
{
    unsigned bit, out=0;
    for(bit=1u;bit<=128u;bit*=2u) {
        unsigned index=(p&bit?4u:0u)+(s&bit?2u:0u)+(d&bit?1u:0u);
        if(code&(1u<<index)) out|=bit;
    }
    return out;
}
static void ternary(void)
{
    unsigned code,k,i,j,mask,p,s,d,expected,dep;
    int x,y,dx,dy,sx,sy,w,h;
    rg_pixel value;
    static const unsigned patterns[]={0,255,0x3c,0xa5};
    /* Every truth table, all combinations of indexed 1/8bpp surfaces,
     * both uniform and mixed-bit patterns, clipped source/destination. */
    for(code=0;code<256u;++code) for(k=0;k<4u;++k)
        for(i=0;i<4u;++i) {
            seed();
            if(i&1u) assert(rg_init(&da,a,32,16,4,64,RG_FMT_INDEX1));
            if(i&2u) assert(rg_init(&db,b,32,16,4,64,RG_FMT_INDEX1));
            mask=(i&1u)?1u:255u;
            p=patterns[k]&mask;
            dep=(code&0x33u)!=((code>>2)&0x33u);
            dx=-2; dy=1; sx=2; sy=-1; w=14; h=8;
            memcpy(backup,a,sizeof(a));
            assert(rg_gdi_blit_pattern(&da,&db,dx,dy,sx,sy,w,h,
                    (unsigned long)code<<16,p,0x12,0x92));
            for(y=0;y<(int)da.surface.height;++y)
                for(x=0;x<(int)da.surface.width;++x) {
                    j=(unsigned)y*(unsigned)da.surface.stride;
                    d=(i&1u)?(backup[j+(unsigned)x/8u]>>(7u-(unsigned)x%8u))&1u:backup[j+(unsigned)x];
                    expected=d;
                    if(x>=dx && x<dx+w && y>=dy && y<dy+h &&
                       (!dep || (x-dx+sx>=0 && x-dx+sx<(int)db.surface.width &&
                                 y-dy+sy>=0 && y-dy+sy<(int)db.surface.height))) {
                        s=0;
                        if(dep) {
                            assert(rg_get_pixel(&db,x-dx+sx,y-dy+sy,&value));
                            s=(unsigned)value;
                            if(i==2u) s=s?0x92u:0x12u;
                            else if(i==1u) s=s==0x92u?1u:0u;
                        }
                        expected=oracle(code,p,s,d)&mask;
                    }
                    assert(rg_get_pixel(&da,x,y,&value) && value==expected);
                }
        }
    /* Preserve old source data for all directions of in-place overlap. */
    for(code=0;code<256u;++code) for(k=0;k<4u;++k) {
        seed();
        dx=(k&1u)?7:3; sx=(k&1u)?3:7;
        dy=(k&2u)?5:2; sy=2;
        assert(rg_gdi_blit_pattern(&da,&da,dx,dy,sx,sy,14,9,
                 (unsigned long)code<<16,0x3cu,0,0));
        for(y=0;y<H;++y) for(x=0;x<W;++x) {
            d=b[y*W+x]; expected=d;
            if(x>=dx && x<dx+14 && y>=dy && y<dy+9)
                expected=oracle(code,0x3c,b[(y-dy+sy)*W+x-dx+sx],d);
            assert(a[y*W+x]==expected);
        }
    }
    seed();
    assert(!rg_gdi_blit_pattern(&da,&db,0,0,0,0,8,8,0x00B80000UL,256,0,0));
    assert(!rg_gdi_blit_pattern(&da,0,0,0,0,0,8,8,0x00B80000UL,0x3c,0,0));
    assert(!memcmp(a,b,sizeof(a)));
    puts("PASS: all 256 solid ROP3, four depth pairs, clipping, overlap and invalid operands");
}
/* Exercise the actual GDI bridge, not only the truth-table evaluator.
 * Compare entire buffers including packed neighbors and row padding. */
static rg_u8 read_mem(void *ctx,rg_offset off)
{ return ((rg_u8 *)ctx)[off]; }
static void write_mem(void *ctx,rg_offset off,rg_u8 val)
{ ((rg_u8 *)ctx)[off]=val; }
static rg_pixel wide_oracle(unsigned code,rg_pixel p,rg_pixel s,rg_pixel d)
{
    unsigned b,idx;
    rg_pixel out=0,bit;
    for(b=0;b<32u;++b) {
        bit=1UL<<b;
        idx=(p&bit?4u:0u)+(s&bit?2u:0u)+(d&bit?1u:0u);
        if(code&(1u<<idx)) out|=bit;
    }
    return out;
}
static void wide_blits(void)
{
    static const rg_pixel masks[]={1UL,3UL,15UL,255UL,65535UL,65535UL,
                                  65535UL,0xffffffUL,0xffffffffUL,0xffffffffUL};
    static rg_u8 dstbuf[160],srcbuf[160],refbuf[160];
    RG_Device dst,src,ref;
    RG_VramOps access;
    RG_PixelFormat fmt;
    rg_offset stride,cap;
    rg_pixel mask,pattern,original[35],source[35],v;
    unsigned f,code,k,layout,i,dep;
    int x,y,dx,dy,sx,sy,ux,uy,overlap;
    unsigned long cases=0;
    access.read_byte=read_mem; access.write_byte=write_mem;
    for(f=0;f<10u;++f) {
        fmt=(RG_PixelFormat)(f+1u); mask=masks[f];
        stride=rg_min_stride(fmt,7)+3UL; cap=stride*5UL;
        assert(cap<=sizeof(dstbuf));
        for(layout=0;layout<2u;++layout) for(code=0;code<256u;++code)
            for(k=0;k<5u;++k) {
                memset(dstbuf,0xA5,sizeof(dstbuf)); memset(srcbuf,0x5A,sizeof(srcbuf));
                if(layout) {
                    assert(rg_init_vram(&dst,7,5,stride,cap,fmt,access,dstbuf));
                    assert(rg_init_vram(&src,7,5,stride,cap,fmt,access,srcbuf));
                } else {
                    assert(rg_init(&dst,dstbuf,7,5,stride,cap,fmt));
                    assert(rg_init(&src,srcbuf,7,5,stride,cap,fmt));
                }
                assert(rg_init(&ref,refbuf,7,5,stride,cap,fmt));
                for(i=0;i<35u;++i) {
                    original[i]=(0x89abcdefUL+0x10203041UL*i)&mask;
                    source[i]=(0xfedcba98UL-0x01020305UL*i)&mask;
                    assert(rg_put_pixel(&dst,(int)(i%7u),(int)(i/7u),original[i]));
                    assert(rg_put_pixel(&src,(int)(i%7u),(int)(i/7u),source[i]));
                }
                memcpy(refbuf,dstbuf,sizeof(dstbuf));
                overlap=k>=2u;
                pattern=k==0u?0UL:k==1u?mask:0xa55a3cc3UL&mask;
                dx=k==2u?1:k==3u?0:-1; sx=k==3u?1:0;
                dy=k==4u?1:0; sy=0;
                dep=(code&0x33u)!=((code>>2)&0x33u);
                assert(rg_gdi_blit_pattern(&dst,overlap?&dst:&src,dx,dy,sx,sy,7,5,
                       (unsigned long)code<<16,pattern,0,0));
                for(y=0;y<5;++y) for(x=0;x<7;++x) {
                    ux=x-dx+sx; uy=y-dy+sy;
                    if(x<dx || x>=dx+7 || y<dy || y>=dy+5 ||
                       (dep && (ux<0 || ux>=7 || uy<0 || uy>=5))) continue;
                    i=(unsigned)y*7u+(unsigned)x;
                    v=dep?(overlap?original[uy*7+ux]:source[uy*7+ux]):0;
                    assert(rg_put_pixel(&ref,x,y,wide_oracle(code,pattern,v,original[i])&mask));
                }
                assert(!memcmp(dstbuf,refbuf,sizeof(dstbuf)));
                ++cases;
            }
        /* A source-free fill must work at all widths. */
        assert(rg_gdi_blit_solid(&dst,0,0,7,5,0x00F00000UL,mask));
        assert(rg_get_pixel(&dst,6,4,&v) && v==mask);
        if(mask<0xffffffffUL) {
            memcpy(refbuf,dstbuf,sizeof(dstbuf));
            assert(!rg_gdi_blit_solid(&dst,0,0,7,5,0x00F00000UL,mask+1UL));
            assert(!memcmp(dstbuf,refbuf,sizeof(dstbuf)));
        }
    }
    assert(rg_init(&dst,dstbuf,7,5,14,70,RG_FMT_RGB565));
    assert(rg_init(&src,srcbuf,7,5,14,70,RG_FMT_RGB555));
    memcpy(refbuf,dstbuf,sizeof(dstbuf));
    assert(!rg_gdi_blit_pattern(&dst,&src,0,0,0,0,7,5,0x00B80000UL,0xa55aUL,0,0));
    assert(!rg_gdi_blit_color(&dst,&src,0,0,0,0,7,5,0x00CC0000UL,0,0));
    assert(!memcmp(dstbuf,refbuf,sizeof(dstbuf)));
    printf("PASS: %lu full-width ROP3 blits, ten formats, flat/callback storage, overlap, padding and rejection\n",cases);
}
static void resolved_dispatch(void)
{
    RG_Brush ignored;
    unsigned i;
    memset(&ignored,0,sizeof(ignored)); /* not a valid tile */
    seed();
    reference(7,5,3,2,26,10,0xccu);
    da.ops.blit=counted;
    intercepts=0;
    assert(rg_gdi_blit_resolved(&da,&da,7,5,3,2,26,10,
                                  0xcc0000UL,0,&ignored,0,0));
    assert(intercepts==1 && !memcmp(a,b,sizeof(a)));
    seed();
    da.ops.fill=counted_fill;
    intercepts=0;
    assert(rg_gdi_blit_resolved(&da,0,-2,1,0,0,12,3,
                                  0xf00000UL,0x5a,0,0,0));
    assert(intercepts==1);
    for(i=0;i<W*H;++i)
        assert(a[i]==(i/W>=1u && i/W<4u && i%W<10u?0x5au:b[i]));
    /* A needed invalid tile refuses rather than falling back to solid. */
    memcpy(backup,a,sizeof(a));
    assert(!rg_gdi_blit_resolved(&da,0,0,0,0,0,8,8,
                                   0xf00000UL,0x5a,&ignored,0,0));
    assert(intercepts==1 && !memcmp(a,backup,sizeof(a)));
    puts("PASS: resolved BitBlt dispatch preserves blit/fill overrides, ignores unused tile, rejects required invalid tile");
}
int main(void)
{
    unsigned rop;
    int n=0;
    for(rop=0;rop<16;++rop) {
        unsigned rop3=rop|(rop<<4);
        seed();
        reference(7,5,3,2,26,10,rop3);
        da.ops.blit=counted;
        intercepts=0;
        assert(rg_gdi_blit_rop3(&da,&da,7,5,3,2,26,10,
                                 (unsigned long)rop3<<16));
        assert(intercepts==1 && memcmp(a,b,sizeof(a))==0);
        ++n;
        seed();
        reference(-4,3,6,-2,35,19,rop3);
        assert(rg_gdi_blit_rop3(&da,&da,-4,3,6,-2,35,19,
                                 (unsigned long)rop3<<16));
        assert(memcmp(a,b,sizeof(a))==0);
        ++n;
    }
    seed();
    memcpy(backup,a,sizeof(a));
    assert(!rg_gdi_blit_rop3(&da,&da,0,0,0,0,8,8,0x00F00021UL));
    assert(memcmp(a,backup,sizeof(a))==0);
    assert(!rg_gdi_blit_rop3(&da,0,0,0,0,0,8,8,0x00CC0020UL));
    assert(!rg_gdi_blit_rop3(&da,&da,0,0,0,0,0,8,0x00CC0020UL));
    /* Exhaustively validate the sixteen source-independent truth tables
     * for indexed 1/8bpp and clipping. Inversion twice restores bytes. */
    for (rop=0;rop<256u;++rop) {
        unsigned i;
        if ((rop&0x33u)!=((rop>>2)&0x33u)) continue;
        seed();
        assert(rg_gdi_blit_solid(&da,-2,1,12,3,(unsigned long)rop<<16,0x5au));
        for(i=0;i<W*H;++i) {
            unsigned expected=b[i];
            if (i/W>=1u && i/W<4u && i%W<10u)
                expected=rg_gdi_rop3_byte(rop,0x5au,0,b[i]);
            assert(a[i]==expected);
        }
    }
    for (rop=0;rop<256u;++rop) {
        unsigned i,bit,old,expected,pattern;
        if ((rop&0x33u)!=((rop>>2)&0x33u)) continue;
        for(pattern=0;pattern<2u;++pattern) {
            seed();
            assert(rg_init(&da,a,32,8,4,32,RG_FMT_INDEX1));
            assert(rg_gdi_blit_solid(&da,3,1,9,3,(unsigned long)rop<<16,pattern));
            for(i=0;i<32u;++i) for(bit=0;bit<8u;++bit) {
                unsigned x=(i%4u)*8u+bit, y=i/4u;
                old=(b[i]>>(7u-bit))&1u;
                expected=old;
                if(x>=3u && x<12u && y>=1u && y<4u)
                    expected=rg_gdi_rop3_byte(rop,(rg_u8)pattern,0,(rg_u8)old)&1u;
                assert(((a[i]>>(7u-bit))&1u)==expected);
            }
        }
    }
    seed();
    assert(rg_init(&da,a,32,8,4,32,RG_FMT_INDEX1));
    memcpy(backup,a,32);
    assert(rg_gdi_blit_solid(&da,0,0,32,8,0x00550009UL,0));
    assert(rg_gdi_blit_solid(&da,0,0,32,8,0x00550009UL,0));
    assert(!memcmp(a,backup,32));
    assert(!rg_gdi_blit_solid(&da,0,0,32,8,0x00CC0020UL,0));
    assert(!memcmp(a,backup,32));
    ternary();
    wide_blits();
    resolved_dispatch();
    puts("PASS: GDI BitBlt bridge: 32 overlap/clipping cases, 16 ROP2 reductions, hardware override, safe rejection, source-independent solid ROPs");
    return 0;
}
