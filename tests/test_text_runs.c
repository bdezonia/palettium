/* Independent pixel reference, operation counts and exact font reads. */
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include "rg_gdi_text.h"
#define W 137u
#define H 132u
#define MAXSTRIDE (4u*W+6u)
#define FONTBASE 13u
static rg_u8 actual[MAXSTRIDE*H], expected[MAXSTRIDE*H];
static rg_u8 font[FONTBASE+2048u], reads[FONTBASE+2048u];
static unsigned long nread,npixel,nfill,npaint,nmemread,nmemwrite;
static unsigned cases;
static rg_u8 read_mem(void *ctx,rg_offset off)
{
    assert(off<sizeof(actual));
    ++nmemread;
    return ((rg_u8 *)ctx)[off];
}
static void write_mem(void *ctx,rg_offset off,rg_u8 v)
{
    assert(off<sizeof(actual));
    ++nmemwrite;
    ((rg_u8 *)ctx)[off]=v;
}
/* Independent raw storage oracle, no use of the tested get/put table. */
static void reference_pixel(unsigned stride,unsigned bpp,unsigned x,
                            unsigned y,rg_pixel color)
{
    rg_offset off=(rg_offset)y*stride+(rg_offset)x*bpp/8u;
    unsigned shift,mask,i;
    if (bpp<8u) {
        shift=8u-bpp-(x*bpp)%8u;
        mask=((1u<<bpp)-1u)<<shift;
        expected[off]=(rg_u8)((expected[off]&~mask)|((unsigned)color<<shift));
    } else {
        for(i=0;i<bpp/8u;++i)
            expected[off+i]=(rg_u8)(color>>(i*8u));
    }
}
static void init_target(RG_Device *d,RG_PixelFormat format,unsigned stride,
                        unsigned callback)
{
    RG_VramOps mem;
    mem.read_byte=read_mem; mem.write_byte=write_mem;
    if(callback) assert(rg_init_vram(d,W,H,stride,(rg_offset)stride*H,
                                   format,mem,actual));
    else assert(rg_init(d,actual,W,H,stride,(rg_offset)stride*H,format));
}
static rg_u8 read_font(void *ctx, rg_offset off)
{
    (void)ctx;
    assert(off>=FONTBASE && off<sizeof(font));
    assert(reads[off]==0); /* no byte is fetched twice */
    reads[off]=1; ++nread;
    return font[off];
}
static void count_pixel(RG_Device *d,int x,int y,rg_pixel p)
{
    assert(x>=0 && y>=0 && (unsigned)x<W && (unsigned)y<H);
    ++npixel; rg_software_pixel(d,x,y,p);
}
static void count_fill(RG_Device *d,int x,int y,int w,int h,rg_pixel p)
{
    assert(x>=0 && y>=0 && w>0 && h>0 &&
           (unsigned)(x+w)<=W && (unsigned)(y+h)<=H);
    ++nfill; npaint+=(unsigned long)w*(unsigned long)h;
    rg_software_fill(d,x,y,w,h,p);
}
static void reset(void)
{
    nread=npixel=nfill=npaint=nmemread=nmemwrite=0;
    memset(reads,0,sizeof(reads));
    memset(actual,0xA5,sizeof(actual));
    memset(expected,0xA5,sizeof(expected));
}
static void one(RG_PixelFormat format,unsigned width,unsigned height,
                int x,int y,const RG_Rect *clip,unsigned pattern,unsigned mode,
                unsigned callback)
{
    RG_Device d;
    RG_Glyph g;
    unsigned row,col,stride,bit,was_set,bpp,run_start=0,per;
    rg_pixel color,mask;
    unsigned long want_reads=0,want_pixels=0,want_runs=0,packed_reads=0,packed_writes=0;
    rg_offset off;
    long gx,gy;
    rg_u8 want[FONTBASE+2048u];
    reset(); memset(want,0,sizeof(want));
    bpp=rg_pixel_bits(format);
    mask=rg_pixel_ops_for_format(format)->mask;
    stride=(unsigned)rg_min_stride(format,W)+3u;
    color=(pattern==0u ? 0xfedcba99UL : pattern==1u ? 0UL :
           pattern==2u ? 0x81234567UL : 0x89abcdefUL)&mask;
    init_target(&d,format,stride,callback);
    if (mode==1u) d.ops.pixel=count_pixel; /* default fill must not bypass */
    if (mode==2u) { d.ops.pixel=count_pixel; d.ops.fill=count_fill; }
    if (mode==3u) { d.ops.pixel=count_pixel; d.ops.fill=0; }
    if (mode==4u) { d.ops.pixel=0; d.ops.fill=count_fill; }
    g.offset=FONTBASE; g.width=width; g.height=height;
    for (off=FONTBASE;off<sizeof(font);++off)
        font[off]=pattern==0u ? 0xFF : pattern==1u ? 0 :
            pattern==2u ? 0xAA : (rg_u8)((off*37UL+off/7UL)^0xD3u);
    /* Reference deliberately uses original column-byte addressing per pixel;
     * count the unique visible source bytes separately from set pixels. */
    per=bpp<8u?8u/bpp:1u;
    for (row=0;row<height;++row) {
        was_set=0;
        for (col=0;col<=width;++col) {
            gx=(long)x+col; gy=(long)y+row;
            if (col==width || gx<0 || gy<0 || gx>=W || gy>=H ||
                (clip && (gx<clip->left || gx>=clip->right ||
                          gy<clip->top || gy>=clip->bottom))) {
                bit=0;
            } else {
                off=FONTBASE+(rg_offset)(col/8u)*height+row;
                if (!want[off]) { want[off]=1; ++want_reads; }
                bit=font[off] & (0x80u>>(col%8u));
            }
            if (!bit && was_set && bpp<8u) {
                unsigned end=(unsigned)gx, first=run_start/per, last=(end-1u)/per;
                packed_writes+=last-first+1u;
                if(first==last) packed_reads+=(run_start%per!=0u || end%per!=0u);
                else packed_reads+=(run_start%per!=0u)+(end%per!=0u);
            }
            if (bit) {
                ++want_pixels; if (!was_set) { ++want_runs; run_start=(unsigned)gx; }
                reference_pixel(stride,bpp,(unsigned)gx,(unsigned)gy,color);
            }
            was_set=bit;
        }
    }
    assert(rg_gdi_text_glyph(&d,x,y,clip,&g,read_font,0,color));
    assert(memcmp(actual,expected,sizeof(actual))==0);
    assert(memcmp(reads,want,sizeof(want))==0 && nread==want_reads);
    if (callback) {
        if(bpp<8u && mode!=1u && mode!=3u) {
            assert(nmemread==packed_reads && nmemwrite==packed_writes);
        } else {
            assert(nmemread==(bpp<8u ? want_pixels : 0UL));
            assert(nmemwrite==want_pixels*(bpp<8u ? 1u : bpp/8u));
        }
    } else assert(nmemread==0 && nmemwrite==0);
    if (mode==1u || mode==3u) assert(npixel==want_pixels && nfill==0);
    if (mode==2u || mode==4u)
        assert(npixel==0 && nfill==want_runs && npaint==want_pixels);
    ++cases;
}
static void rectangles(RG_PixelFormat format,unsigned callback)
{
    RG_Device d;
    RG_Rect r,c;
    RG_Glyph g;
    unsigned x,y,bpp,stride;
    rg_pixel color,mask;
    reset();
    bpp=rg_pixel_bits(format);
    stride=(unsigned)rg_min_stride(format,W)+3u;
    mask=rg_pixel_ops_for_format(format)->mask;
    color=0xfedcba99UL&mask;
    init_target(&d,format,stride,callback);
    d.ops.pixel=count_pixel; d.ops.fill=count_fill;
    r.left=-5; r.top=3; r.right=20; r.bottom=20;
    c.left=2; c.top=6; c.right=11; c.bottom=16;
    assert(rg_gdi_text_fill(&d,r,&c,color));
    for(y=6;y<16u;++y) for(x=2;x<11u;++x)
        reference_pixel(stride,bpp,x,y,color);
    assert(!memcmp(actual,expected,sizeof(actual)));
    assert(nfill==1 && npixel==0 && npaint==90);
    c.left=c.right;
    assert(rg_gdi_text_fill(&d,r,&c,color));
    assert(nfill==1);
    c.left=21; c.right=24;
    assert(rg_gdi_text_fill(&d,r,&c,color));
    assert(nfill==1);
    c.left=2; c.right=11; d.ops.fill=0;
    color=mask^color;
    assert(rg_gdi_text_fill(&d,r,&c,color));
    for(y=6;y<16u;++y) for(x=2;x<11u;++x)
        reference_pixel(stride,bpp,x,y,color);
    assert(npixel==90 && !memcmp(actual,expected,sizeof(actual)));
    g.width=9; g.height=2; g.offset=FONTBASE;
    if(mask<ULONG_MAX) {
        assert(!rg_gdi_text_fill(&d,r,&c,mask+1UL));
        assert(!rg_gdi_text_glyph(&d,4,7,&c,&g,read_font,0,mask+1UL));
        assert(npixel==90 && nread==0);
        assert(!memcmp(actual,expected,sizeof(actual)));
    }
    d.ops.pixel=0;
    assert(!rg_gdi_text_fill(&d,r,&c,color));
    d.ops.pixel=count_pixel; d.surface.pixel_ops=0;
    assert(!rg_gdi_text_fill(&d,r,&c,color));
    assert(!rg_gdi_text_glyph(&d,4,7,&c,&g,read_font,0,color));
    assert(npixel==90 && nread==0);
    assert(!memcmp(actual,expected,sizeof(actual)));
}
int main(void)
{
    static const unsigned widths[]={1,7,8,9,17,128};
    RG_Rect clip,empty;
    RG_Device d;
    RG_Glyph g;
    unsigned f,w,p,m,cb;
    clip.left=5; clip.top=4; clip.right=109; clip.bottom=90;
    empty.left=empty.right=5; empty.top=0; empty.bottom=H;
    for (f=RG_FMT_INDEX1;f<=RG_FMT_ARGB8888;++f)
        for (cb=0;cb<2u;++cb) for (w=0;w<sizeof(widths)/sizeof(widths[0]);++w)
        for (p=0;p<4u;++p) for (m=0;m<5u;++m) {
            RG_PixelFormat format=(RG_PixelFormat)f;
            one(format,widths[w],128,3,2,0,p,m,cb);
            one(format,widths[w],13,-3,-2,&clip,p,m,cb);
            one(format,widths[w],13,4,2,&clip,p,m,cb);
            one(format,widths[w],13,133,128,0,p,m,cb);
            one(format,widths[w],13,0,0,&empty,p,m,cb);
        }
    one(RG_FMT_INDEX8,128,128,-32768,32767,0,0,2,0);
    one(RG_FMT_INDEX1,128,128,32767,-32768,0,0,2,0);
    one(RG_FMT_INDEX8,128,128,0,0,0,0,2,0);
    assert(nread==2048UL && nfill==128UL && npaint==16384UL);
    printf("Dense 128x128: glyph reads 16384 -> %lu; drawing calls 16384 -> %lu\n",nread,nfill);
    for(f=RG_FMT_INDEX1;f<=RG_FMT_ARGB8888;++f)
        for(cb=0;cb<2u;++cb) rectangles((RG_PixelFormat)f,cb);
    puts("PASS: 20 full-width text fill and rejection cases");
    g.width=9; g.height=2; g.offset=ULONG_MAX-1UL;
    assert(rg_init(&d,actual,W,H,MAXSTRIDE,sizeof(actual),RG_FMT_INDEX8));
    assert(!rg_gdi_text_glyph(&d,0,0,0,&g,read_font,0,1));
    printf("PASS: %u independent text cases across all ten formats, exact font/storage traffic, runs, padding, clipping and overrides\n",cases);
    return 0;
}
