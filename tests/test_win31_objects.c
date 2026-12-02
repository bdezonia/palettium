/* v0026 host C89 regression: exact Win3.x logical object ABI, physical
 * palette colors, nominal pens, brushes, hatch phase, clipped ROP2 output. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "pal_objects.h"
#include "rg_gdi_output.h"
#include "rg_gdi_rop.h"

#define W 24u
#define H 18u
static rg_u8 pixels[W*H];
static unsigned writes;
static void counted_pixel(RG_Device *dev, int x, int y, rg_pixel c)
{
    ++writes;
    rg_software_pixel(dev,x,y,c);
}
static unsigned fills;
static void counted_fill(RG_Device *dev,int x,int y,int w,int h,rg_pixel c)
{
    ++fills;
    rg_software_fill(dev,x,y,w,h,c);
}
static rg_u8 at(unsigned x, unsigned y) { return pixels[y*W+x]; }

/* Independent per-bit oracle; high-bit values expose Win16 unsigned-int
 * truncation as well as accidental 8-bit conversion. */
static rg_pixel oracle(unsigned rop, rg_pixel p, rg_pixel d, rg_pixel mask)
{
    unsigned bit, k;
    rg_pixel result=0, m;
    for (bit=0;bit<32u;++bit) {
        m=1UL<<bit;
        k=((p&m)?2u:0u)|((d&m)?1u:0u);
        if ((mask&m) && ((rop-1u)&(1u<<k))) result|=m;
    }
    return result;
}

static void test_full_width_objects(void)
{
    static const RG_PixelFormat formats[]={RG_FMT_INDEX1,RG_FMT_INDEX2,
        RG_FMT_INDEX4,RG_FMT_INDEX8,RG_FMT_INDEX16,RG_FMT_RGB555,
        RG_FMT_RGB565,RG_FMT_RGB888,RG_FMT_XRGB8888,RG_FMT_ARGB8888};
    static const rg_pixel masks[]={1UL,3UL,15UL,255UL,65535UL,65535UL,
        65535UL,16777215UL,0xffffffffUL,0xffffffffUL};
    rg_u8 buf[8*39], prior[sizeof(buf)];
    RG_Device dev;
    RG_Pen p, invalid;
    RG_Brush b, hatch;
    RG_Rect r, clip;
    rg_pixel mask, pen, fg, bg, old, actual, expected;
    unsigned f, rop, mode, x,y,i;
    for (f=0;f<10u;++f) {
        mask=masks[f]; pen=0xd3b5f179UL&mask;
        fg=0xe4a6c28eUL&mask; bg=0x9f517bc3UL&mask;
        old=0x654321abUL&mask;
        assert(rg_init(&dev,buf,9,8,39,sizeof(buf),formats[f]));
        assert(dev.surface.pixel_ops->mask==mask);
        assert(rg_pen_realize_physical(formats[f],RG_PEN_INSIDEFRAME,99,pen,&p));
        assert(p.color==pen && p.width==1 && p.style==RG_PEN_SOLID);
        assert(rg_brush_realize_physical(formats[f],RG_BRUSH_SOLID,fg,0,0,0,0,&b));
        assert(rg_brush_realize_physical(formats[f],RG_BRUSH_HATCHED,fg,bg,4,1,2,&hatch));
        r.left=1;r.top=1;r.right=8;r.bottom=7;
        clip.left=2;clip.top=0;clip.right=7;clip.bottom=8;
        for (rop=1;rop<=16u;++rop) for (mode=1;mode<=2u;++mode) {
            memset(buf,0xa5,sizeof(buf));
            rg_software_fill(&dev,0,0,9,8,old);
            memcpy(prior,buf,sizeof(buf));
            assert(rg_gdi_output_rectangle(&dev,r,&clip,&p,mode==1?&b:&hatch,rop,mode));
            for (y=0;y<8u;++y) for (x=0;x<9u;++x) {
                expected=old;
                if (x>=2u && x<7u && y>=1u && y<7u) {
                    if (y==1u || y==6u) expected=oracle(rop,pen,old,mask);
                    else expected=oracle(rop,mode==1 || ((x+1u)&7u)==0u || ((y+2u)&7u)==0u?fg:bg,old,mask);
                }
                assert(rg_get_pixel(&dev,(int)x,(int)y,&actual) && actual==expected);
            }
            for(y=0;y<8u;++y) for(i=(unsigned)rg_min_stride(formats[f],9);i<39u;++i)
                assert(buf[y*39u+i]==prior[y*39u+i]);
            rg_software_fill(&dev,0,0,9,8,old);
            assert(rg_gdi_output_scanline(&dev,3,0,9,&clip,0,&hatch,rop,mode));
            for (x=0;x<9u;++x) {
                expected=old;
                if (x>=2u && x<7u) {
                    if (((x+1u)&7u)==0u) expected=oracle(rop,fg,old,mask);
                    else if (mode==2u) expected=oracle(rop,bg,old,mask);
                }
                assert(rg_get_pixel(&dev,(int)x,3,&actual) && actual==expected);
            }
            rg_software_fill(&dev,0,0,9,8,old);
            assert(rg_gdi_output_segment(&dev,0,2,9,2,&clip,&p,rop));
            for (x=0;x<9u;++x) {
                expected=(x>=2u && x<7u)?oracle(rop,pen,old,mask):old;
                assert(rg_get_pixel(&dev,(int)x,2,&actual) && actual==expected);
            }
        }
        if (mask<0xffffffffUL) {
            invalid=p; invalid.color=(RG_PhysicalColor)(mask+1UL);
            memcpy(prior,buf,sizeof(buf));
            assert(!rg_pen_realize_physical(formats[f],0,1,mask+1UL,&p));
            assert(p.color==pen);
            assert(!rg_brush_realize_physical(formats[f],0,mask+1UL,0,0,0,0,&b));
            assert(b.foreground==fg);
            assert(!rg_gdi_output_rectangle(&dev,r,0,&invalid,&b,13,2));
            assert(!memcmp(buf,prior,sizeof(buf)));
        }
    }
    puts("PASS: 10 formats, 16 ROP2s, full-width pens, solid/hatch brushes, clipped rectangles, scanlines and segments");
}

int main(void)
{
    RG_Palette palette;
    RG_Pen pen, nullpen, broken;
    RG_Brush solid, hollow, hatch, badbrush;
    RG_Device dev;
    RG_Rect r, clip;
    unsigned short table[256];
    unsigned i, rop, bg;
    int x,y,w,h,kind;
    rg_u8 reference[W*H];
    assert(pal_object_layout_ok());
    rg_palette_init(&palette);
    assert(pal_object_mono_color(&palette,0u,&bg) && bg==0u);
    assert(pal_object_mono_color(&palette,255u,&bg) && bg==1u);
    assert(pal_object_mono_color(&palette,1u,&bg) && bg==0u);
    assert(!pal_object_mono_color(&palette,256u,&bg));
    assert(!pal_object_mono_color(&palette,0u,0));
    /* Every grayscale level maps to the nearest 1/64 mono coverage.
     * Black/white remain solid and explicit palette indices retain
     * their established nearest-bit interpretation. */
    for (i=0;i<256u;++i) {
        unsigned j,n=0,expected=(i*64u+127u)/255u;
        rg_pixel rgb=(rg_pixel)i*0x010101UL;
        assert(rg_brush_realize(&palette,RG_BRUSH_SOLID,rgb,0,0,2,3,&solid));
        solid.tile[0]=rgb|PAL_SOLID_RGB_TAG;
        assert(pal_object_mono_brush(&palette,&solid));
        assert(rg_brush_valid_for_format(&solid,RG_FMT_INDEX1));
        if (expected==0u || expected==64u) {
            assert(solid.style==RG_BRUSH_SOLID);
            n=solid.foreground?64u:0u;
        } else {
            assert(solid.style==RG_BRUSH_PATTERN && solid.pattern_depth==1u);
            assert(solid.phase_x==6u && solid.phase_y==5u);
            for(j=0;j<64u;++j) n+=(unsigned)solid.tile[j];
        }
        assert(n==expected);
    }
    assert(rg_brush_realize(&palette,RG_BRUSH_SOLID,0xFF0000FFUL,0,0,0,0,&solid));
    assert(pal_object_mono_brush(&palette,&solid) && solid.style==RG_BRUSH_SOLID && solid.foreground==1u);
    puts("PASS: all 256 grayscale brush densities, mono endpoints, origin and explicit index policy");
    for (i=0; i<256u; ++i) table[i] = (unsigned short)i;
    table[20]=111;
    assert(rg_palette_set_translation(&palette,table));
    assert(pal_object_background(&palette,42UL,&bg) && bg==42u);
    assert(pal_object_background(&palette,0xFF000014UL,&bg) && bg==111u);
    assert(!pal_object_background(&palette,0xFF000100UL,&bg));
    assert(!pal_object_background(&palette,256UL,&bg));
    assert(rg_pen_realize(&palette,4,99,0xFF000014UL,&pen));
    assert(rg_pen_valid(&pen) && pen.style==RG_PEN_SOLID &&
           pen.width==1u && pen.color==111u);
    assert(rg_pen_realize(&palette,RG_PEN_NULL,0,0xFFFFFFFFUL,&nullpen));
    assert(rg_pen_valid(&nullpen) && nullpen.style==RG_PEN_NULL);
    assert(rg_pen_realize(&palette,RG_PEN_INSIDEFRAME,2,0x000000ffUL,&broken));
    assert(rg_pen_valid(&broken) && broken.style==RG_PEN_SOLID &&
           broken.width==1u && broken.color==249u);
    assert(rg_pen_realize(&palette,RG_PEN_INSIDEFRAME,2,0x00ffff00UL,&broken));
    assert(rg_pen_valid(&broken) && broken.color==254u);
    assert(!rg_pen_realize(&palette,7,1,0,&broken));
    assert(!rg_pen_realize(&palette,0,1,0xFF000100UL,&broken));
    assert(rg_brush_realize(&palette,RG_BRUSH_SOLID,0xFF000014UL,
                             0,0,0,0,&solid));
    assert(rg_brush_valid(&solid) && solid.foreground==111u);
    assert(rg_brush_realize(&palette,RG_BRUSH_HOLLOW,0xFFFFFFFFUL,
                             0,0,0,0,&hollow));
    assert(rg_brush_valid(&hollow) && hollow.style==RG_BRUSH_HOLLOW);
    assert(rg_brush_realize(&palette,RG_BRUSH_HATCHED,0xFF000014UL,
                             42,4,1,2,&hatch));
    assert(rg_brush_valid(&hatch) && hatch.foreground==111u &&
           hatch.background==42u && hatch.hatch==4u);
    assert(rg_brush_hatch_foreground(&hatch,7,6)); /* (7+1)%8==0 */
    assert(rg_brush_hatch_foreground(&hatch,0,6)); /* (6+2)%8==0 */
    assert(!rg_brush_hatch_foreground(&hatch,0,0));
    /* Independently exercise each of the six standard Win3.x hatches. */
    for (i=0; i<6u; ++i) {
        assert(rg_brush_realize(&palette,RG_BRUSH_HATCHED,
                0xFF000014UL,42,i,0,0,&hatch));
        assert(rg_brush_hatch_foreground(&hatch,0,0));
        if (i==0u) {
            assert(rg_brush_hatch_foreground(&hatch,4,0));
            assert(!rg_brush_hatch_foreground(&hatch,0,4));
        } else if (i==1u) {
            assert(rg_brush_hatch_foreground(&hatch,0,4));
            assert(!rg_brush_hatch_foreground(&hatch,4,0));
        } else if (i==2u) {
            assert(rg_brush_hatch_foreground(&hatch,1,7));
            assert(!rg_brush_hatch_foreground(&hatch,1,1));
        } else if (i==3u) {
            assert(rg_brush_hatch_foreground(&hatch,3,3));
            assert(!rg_brush_hatch_foreground(&hatch,1,7));
        } else if (i==4u) {
            assert(rg_brush_hatch_foreground(&hatch,4,0));
            assert(rg_brush_hatch_foreground(&hatch,0,4));
        } else {
            assert(rg_brush_hatch_foreground(&hatch,1,7));
            assert(rg_brush_hatch_foreground(&hatch,3,3));
        }
    }
    assert(rg_brush_realize(&palette,RG_BRUSH_HATCHED,
                             0xFF000014UL,42,4,1,2,&hatch));
    assert(!rg_brush_realize(&palette,RG_BRUSH_PATTERN,0,0,0,0,0,&badbrush));
    assert(!rg_brush_realize(&palette,RG_BRUSH_HATCHED,0,0,6,0,0,&badbrush));
    assert(!rg_brush_realize(&palette,RG_BRUSH_HATCHED,0,256,0,0,0,&badbrush));
    assert(!rg_brush_realize(&palette,RG_BRUSH_SOLID,0xFF000100UL,
                             0,0,0,0,&badbrush));
    assert(rg_init(&dev,pixels,W,H,W,sizeof(pixels),RG_FMT_INDEX8));
    dev.ops.pixel=counted_pixel;
    r.left=4; r.top=4; r.right=12; r.bottom=10;
    clip.left=7; clip.top=2; clip.right=20; clip.bottom=8;
    memset(pixels,3,sizeof(pixels)); writes=0;
    assert(rg_gdi_output_rectangle(&dev,r,&clip,&pen,&solid,13,2));
    assert(writes>0);
    assert(at(6,6)==3 && at(7,6)==111 && at(9,6)==111);
    assert(at(9,8)==3 && at(11,7)==111 && at(12,6)==3);
    /* Null/hollow draw nothing while still reporting success. */
    memset(pixels,3,sizeof(pixels)); writes=0;
    assert(rg_gdi_output_rectangle(&dev,r,0,&nullpen,&hollow,13,2));
    assert(writes==0 && at(4,4)==3);
    /* Six hatches: opaque gaps take physical background; transparent skips. */
    memset(pixels,3,sizeof(pixels)); writes=0;
    r.left=0; r.top=0; r.right=16; r.bottom=16;
    assert(rg_gdi_output_rectangle(&dev,r,0,0,&hatch,13,2));
    assert(at(7,6)==111 && at(2,2)==42);
    memset(pixels,3,sizeof(pixels)); writes=0;
    assert(rg_gdi_output_rectangle(&dev,r,0,0,&hatch,13,1));
    assert(at(7,6)==111 && at(2,2)==3);
    /* Border is not filled twice: XOR pen must not XOR brush first. */
    r.left=4; r.top=4; r.right=8; r.bottom=8;
    memset(pixels,0,sizeof(pixels)); writes=0;
    assert(rg_gdi_output_rectangle(&dev,r,0,&pen,&solid,7,2));
    assert(at(4,4)==111u && at(5,5)==111u);
    assert(writes==16u); /* 12 border + 4 interior; exactly one each */
    /* ROP2 results match shared Pixel exactly for all operations. */
    r.left=0; r.top=0; r.right=1; r.bottom=1;
    for (rop=1; rop<=16; ++rop) {
        pixels[0]=0xA5;
        assert(rg_gdi_output_rectangle(&dev,r,0,0,&solid,rop,2));
        assert(pixels[0]==rg_gdi_rop2_byte(rop,111u,0xA5));
    }
    writes=0; broken=pen; broken.signature=0;
    assert(!rg_gdi_output_rectangle(&dev,r,0,&broken,&solid,13,2));
    assert(writes==0);
    assert(!rg_gdi_output_rectangle(&dev,r,0,&pen,&solid,0,2));
    assert(!rg_gdi_output_rectangle(&dev,r,0,&pen,&solid,13,3));
    r.left=10; r.right=9;
    assert(!rg_gdi_output_rectangle(&dev,r,0,&pen,&solid,13,2));
    assert(writes==0);
    /* Compare optimized COPY spans with the original pixel-only path.
     * Include degenerate, clipped and skinny rectangles, distinct pen
     * and brush colors, and no-pen / no-brush / hollow variants. */
    pen.color=19u;
    clip.left=2; clip.top=3; clip.right=19; clip.bottom=15;
    for (kind=0;kind<6;++kind) {
        const RG_Pen *p=(kind&1) ? &pen : 0;
        const RG_Brush *b=kind<2 ? &solid : kind<4 ? &hollow : 0;
        for (x=-2;x<22;x+=3) for (y=-2;y<17;y+=3)
        for (w=0;w<=7;++w) for (h=0;h<=7;++h) {
            r.left=x;r.top=y;r.right=x+w;r.bottom=y+h;
            memset(pixels,3,sizeof(pixels));
            dev.ops.fill=0;
            assert(rg_gdi_output_rectangle(&dev,r,&clip,p,b,13,2));
            memcpy(reference,pixels,sizeof(pixels));
            memset(pixels,3,sizeof(pixels));
            dev.ops.fill=counted_fill;writes=0;
            assert(rg_gdi_output_rectangle(&dev,r,&clip,p,b,13,2));
            assert(!memcmp(reference,pixels,sizeof(pixels)) && writes==0);
        }
    }
    assert(fills>0u);
    fills=writes=0;
    assert(rg_gdi_output_scanline(&dev,4,0,20,&clip,&pen,&solid,13,2));
    assert(fills==1u && writes==0u && at(2,4)==111u && at(18,4)==111u);
    fills=writes=0;
    assert(rg_gdi_output_scanline(&dev,4,2,19,&clip,&pen,&solid,7,2));
    assert(fills==0u && writes==17u);
    test_full_width_objects();
    puts("PASS: COPY fill dispatch, 21,504 clipped rectangle cases and pixel override fallback");
    puts("PASS: Win3.x object wire layout, pens/brushes, 6 hatches, clipped ROP2 rectangle");
    return 0;
}
