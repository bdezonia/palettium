#include <stddef.h>
#include "pal_objects.h"

int pal_object_layout_ok(void)
{
    return sizeof(PAL_LogicalPen) == 10u &&
           offsetof(PAL_LogicalPen, width) == 2u &&
           offsetof(PAL_LogicalPen, color) == 6u &&
           sizeof(PAL_LogicalBrush) == 12u &&
           offsetof(PAL_LogicalBrush, color) == 2u &&
           offsetof(PAL_LogicalBrush, hatch) == 6u &&
           offsetof(PAL_LogicalBrush, background) == 8u &&
           sizeof(PAL_Rect16) == 8u &&
           sizeof(RG_PhysicalColor) == 4u &&
           sizeof(RG_Pen) == 12u && offsetof(RG_Pen,color) == 4u &&
           offsetof(RG_Pen,width) == 8u &&
           sizeof(RG_Brush) == 276u && offsetof(RG_Brush,foreground) == 4u &&
           offsetof(RG_Brush,background) == 8u && offsetof(RG_Brush,tile) == 20u;
}

int pal_object_background(const RG_Palette *palette, PAL_U32 specified,
                          unsigned *physical)
{
    unsigned index;
    if (!palette || !physical || !palette->initialized) return 0;
    if ((specified & 0xFFFF0000UL) == 0xFF000000UL) {
        index = (unsigned)(specified & 0xFFFFUL);
        if (!rg_palette_translate(palette, index, &index)) return 0;
    } else {
        if (specified >= 256UL) return 0;
        index = (unsigned)specified;
    }
    if (index >= 256u) return 0;
    *physical = index;
    return 1;
}

int pal_object_mono_color(const RG_Palette *palette, unsigned physical,
                          unsigned *bit)
{
    RG_Color rgb;
    unsigned sum;
    if (!bit || !rg_palette_get_entry(palette,physical,&rgb)) return 0;
    /* Match the existing monochrome ColorInfo nearest black/white policy.
     * The sum is bounded by 765 and fits even a Win16 unsigned int. */
    sum=(unsigned)rgb.red+(unsigned)rgb.green+(unsigned)rgb.blue;
    *bit=sum>=383u ? 1u : 0u;
    return 1;
}

/* Translate a logical solid brush to a physical mono solid or ordered tile.
 * Intermediate RGB colors are not pens: they need spatial coverage, not
 * the nearest black/white bit. Preserve raw/indexed solids' prior policy.
 * Only the Win16 adapter interprets the unused solid tile word. */
int pal_object_rgb_dither(RG_Brush *brush)
{
    static const unsigned char threshold[64]={
         0,32, 8,40, 2,34,10,42,
        48,16,56,24,50,18,58,26,
        12,44, 4,36,14,46, 6,38,
        60,28,52,20,62,30,54,22,
         3,35,11,43, 1,33, 9,41,
        51,19,59,27,49,17,57,25,
        15,47, 7,39,13,45, 5,37,
        63,31,55,23,61,29,53,21
    };
    rg_pixel rgb;
    unsigned count, sum, i;
    if (!brush || brush->style!=RG_BRUSH_SOLID) return 0;
    rgb=brush->tile[0];
    if ((rgb&0xff000000UL)!=PAL_SOLID_RGB_TAG) return 0;
    sum=(unsigned)(rgb&255UL)+(unsigned)((rgb>>8)&255UL)+
        (unsigned)((rgb>>16)&255UL);
    /* Equal-channel intensity matches existing mono ColorInfo policy.
     * 765*64+382 fits unsigned 16-bit arithmetic. */
    count=(sum*64u+382u)/765u;
    if (!count || count==64u) {
        brush->foreground=(count!=0u);
        return 1;
    }
    brush->style=RG_BRUSH_PATTERN;
    brush->pattern_depth=1u;
    brush->phase_x=(8u-brush->phase_x)&7u;
    brush->phase_y=(8u-brush->phase_y)&7u;
    for (i=0;i<64u;++i) brush->tile[i]=(threshold[i]<count);
    return 1;
}

int pal_object_mono_brush(const RG_Palette *palette, RG_Brush *brush)
{
    unsigned bit;
    if (!brush || brush->style!=RG_BRUSH_SOLID) return 0;
    if ((brush->tile[0]&0xff000000UL)==PAL_SOLID_RGB_TAG)
        return pal_object_rgb_dither(brush);
    if (!pal_object_mono_color(palette,brush->foreground,&bit)) return 0;
    brush->foreground=bit;
    return 1;
}

/* The one Win16 tile resolver. Caller owns the mutable near copy;
 * a failure discards the private copy. A single traversal validates
 * and transforms; no second pass over native hot tile paths. */
int pal_object_resolve_tile(RG_Brush *b, RG_PixelFormat display,
    RG_PixelFormat dst, rg_pixel fg, rg_pixel bg,
    PAL_ObjectMonoFn mono, const void *ctx)
{
    const RG_PixelOps *ops=rg_pixel_ops_for_format(display);
    unsigned i,bit;
    if (!ops || !b || b->style!=RG_BRUSH_PATTERN ||
        (dst!=display && dst!=RG_FMT_INDEX1) ||
        (b->pattern_depth!=1u && b->pattern_depth!=ops->bits_per_pixel) ||
        !rg_brush_valid(b))
        return 0;
    if (b->pattern_depth==1u) {
        if (dst==RG_FMT_INDEX1) {
            if (fg==ops->mask) fg=1;
            if (bg==ops->mask) bg=1;
            if (fg>1UL || bg>1UL) return 0;
        } else if (fg>ops->mask || bg>ops->mask) return 0;
        for(i=0;i<64u;++i) {
            if(b->tile[i]>1UL) return 0;
            b->tile[i]=(RG_PhysicalColor)(b->tile[i]?bg:fg);
        }
    } else {
        for(i=0;i<64u;++i) {
            if(b->tile[i]>ops->mask) return 0;
            if(dst==RG_FMT_INDEX1) {
                if(!mono || !mono(ctx,b->tile[i],&bit) || bit>1u) return 0;
                b->tile[i]=(RG_PhysicalColor)bit;
            }
        }
    }
    b->pattern_depth=(dst==RG_FMT_INDEX1?1u:ops->bits_per_pixel);
    return 1;
}

int pal_object_palette_mono(const void *ctx,rg_pixel color,unsigned *bit)
{
    if(color>255UL) return 0;
    return pal_object_mono_color((const RG_Palette *)ctx,(unsigned)color,bit);
}

/* Shared Win16 logical-to-physical object realization. Profile policies
 * translate colors; cached object format and RGB intent are common. */
static int palette_color_info(const void *ctx,PAL_U32 input,int forward,
                              rg_pixel *logical,rg_pixel *physical)
{
    return rg_palette_color_info((const RG_Palette *)ctx,input,forward,
                                  logical,physical);
}
static int palette_bg(const void *ctx,PAL_U32 input,rg_pixel *out)
{
    unsigned physical;
    if(!pal_object_background((const RG_Palette *)ctx,input,&physical)) return 0;
    *out=physical;return 1;
}

static int palette_logical_index(const void *ctx,PAL_U32 input,rg_pixel *out)
{
    unsigned idx;
    if(input>255UL || !rg_palette_translate((const RG_Palette *)ctx,
                                             (unsigned)input,&idx)) return 0;
    *out=idx; return 1;
}

int pal_ddi_policy_index8(PAL_ObjectPolicy *p,const RG_Palette *palette)
{
    if(!p || !palette || !palette->initialized) return 0;
    p->format=RG_FMT_INDEX8;p->context=palette;
    p->color_info=palette_color_info;p->background=palette_bg; p->logical_index=palette_logical_index;
    p->mono=pal_object_palette_mono;return 1;
}
int pal_ddi_policy_valid(const PAL_ObjectPolicy *p)
{
    return p && p->context && p->color_info && p->background && p->logical_index && p->mono &&
        p->format!=RG_FMT_INDEX1 && rg_pixel_ops_for_format(p->format)!=0;
}

int pal_ddi_color_info(const PAL_ObjectPolicy *m,RG_PixelFormat fmt,
                       PAL_U32 input,int forward,rg_pixel *logical,
                       rg_pixel *physical)
{
    rg_pixel idx;
    unsigned sum;
    if(!pal_ddi_policy_valid(m) || !logical ||
       (forward && (!physical || physical==logical))) return 0;
    if(fmt==m->format)
        return m->color_info(m->context,input,forward,logical,physical);
    if(fmt!=RG_FMT_INDEX1) return 0;
    if(forward) {
        if(input&0xff000000UL) return 0;
        sum=(unsigned)(input&255UL)+(unsigned)((input>>8)&255UL)+
            (unsigned)((input>>16)&255UL);
        idx=(sum>=383u);
        *physical=idx;
    } else {
        if(input>1UL) return 0;
        idx=input;
    }
    *logical=idx?0xffffffUL:0UL;
    return 1;
}

int pal_ddi_pen_realize(const PAL_ObjectPolicy *m,const PAL_LogicalPen *p,RG_Pen *out)
{
    rg_pixel color=0,logical;
    if(!pal_ddi_policy_valid(m) || !p || !out || !pal_object_layout_ok() ||
       p->style>RG_PEN_INSIDEFRAME) return 0;
    if(p->style!=RG_PEN_NULL && !pal_ddi_color_info(m,m->format,p->color,1,&logical,&color))
        return 0;
    return rg_pen_realize_physical(m->format,p->style,p->width.x,color,out);
}

int pal_ddi_brush_realize(const PAL_ObjectPolicy *m,const PAL_LogicalBrush *b,
                             unsigned ox,unsigned oy,RG_Brush *out)
{
    rg_pixel color=0,bg=0,logical;
    if(!pal_ddi_policy_valid(m) || !b || !out || !pal_object_layout_ok() ||
       b->style>RG_BRUSH_HATCHED) return 0;
    if(b->style!=RG_BRUSH_HOLLOW && !pal_ddi_color_info(m,m->format,b->color,1,&logical,&color))
        return 0;
    if(b->style==RG_BRUSH_HATCHED && !m->background(m->context,b->background,&bg))
        return 0;
    if(!rg_brush_realize_physical(m->format,b->style,color,bg,
                                  b->hatch,ox,oy,out)) return 0;
    if(out->style==RG_BRUSH_SOLID && !(b->color&0xff000000UL))
        out->tile[0]=b->color|PAL_SOLID_RGB_TAG;
    return 1;
}


int pal_ddi_draw_layout_ok(void)
{
    return sizeof(PAL_DDIDrawMode)==12u &&
        offsetof(PAL_DDIDrawMode,background_mode)==2u &&
        offsetof(PAL_DDIDrawMode,background)==4u &&
        offsetof(PAL_DDIDrawMode,text)==8u;
}
int pal_ddi_draw_geometry(const PAL_DDIDrawMode *m)
{
    return m && pal_ddi_draw_layout_ok() &&
        m->rop2>=1u && m->rop2<=16u &&
        m->background_mode>=1u && m->background_mode<=2u;
}

static int mono_color(const PAL_ObjectPolicy *m,RG_PhysicalColor *p)
{
    unsigned bit;
    if(!m->mono(m->context,*p,&bit) || bit>1u) return 0;
    *p=bit;return 1;
}

int pal_ddi_pen_resolve(const PAL_ObjectPolicy *m,RG_PixelFormat fmt,
                          const RG_Pen *p,RG_Pen *out)
{
    RG_Pen t;
    if(!pal_ddi_policy_valid(m) || !out || !rg_pen_valid_for_format(p,m->format) ||
       (fmt!=m->format && fmt!=RG_FMT_INDEX1)) return 0;
    t=*p;
    if(fmt==RG_FMT_INDEX1 && t.style!=RG_PEN_NULL && !mono_color(m,&t.color))
        return 0;
    *out=t;return 1;
}

int pal_ddi_draw_colors(RG_PixelFormat fmt,const PAL_DDIDrawMode *m,
                        rg_pixel *fg,rg_pixel *bg)
{
    const RG_PixelOps *ops=rg_pixel_ops_for_format(fmt);
    if(!ops || !m || !fg || !bg || fg==bg || !pal_ddi_draw_layout_ok() ||
       m->text>ops->mask || m->background>ops->mask) return 0;
    *fg=m->text; *bg=m->background;
    return 1;
}

int pal_ddi_dib_color(const PAL_ObjectPolicy *m,RG_PixelFormat fmt,
                       PAL_U16 word,rg_pixel *out)
{
    const RG_PixelOps *ops;
    rg_pixel physical;
    unsigned bit;
    if(!pal_ddi_policy_valid(m) || !out ||
       (fmt!=m->format && fmt!=RG_FMT_INDEX1)) return 0;
    ops=rg_pixel_ops_for_format(m->format);
    if(fmt==RG_FMT_INDEX1 && (word==0u || word==0xffffu)) {
        *out=(word!=0u); return 1;
    }
    if(word>ops->mask) return 0;
    if(fmt==m->format) {
        *out=word; return 1; /* DDB uses logical palette indices */
    }
    if(!m->logical_index(m->context,word,&physical) ||
       !m->mono(m->context,physical,&bit) || bit>1u) return 0;
    *out=bit; return 1;
}

/* Text physical colors are both meaningful for monochrome glyphs.
 * Preserve the native legacy fallback when given display-index pairs. */
int pal_ddi_text_colors(RG_PixelFormat display,RG_PixelFormat fmt,
    const PAL_DDIDrawMode *m,rg_pixel *fg,rg_pixel *bg)
{
    const RG_PixelOps *ops=rg_pixel_ops_for_format(display);
    rg_pixel f,b;
    if(!ops || !fg || !bg || fg==bg ||
       (fmt!=display && fmt!=RG_FMT_INDEX1) ||
       !pal_ddi_draw_colors(display,m,&f,&b)) return 0;
    if(fmt==RG_FMT_INDEX1) {
        if((f<=1UL || f==ops->mask) && (b<=1UL || b==ops->mask)) {
            f=(f!=0); b=(b!=0);
        } else {
            f=(f==b); b=1;
        }
    }
    *fg=f; *bg=b; return 1;
}

int pal_ddi_brush_resolve_inplace(const PAL_ObjectPolicy *m,RG_PixelFormat fmt,
    RG_Brush *b,const PAL_DDIDrawMode *mode)
{
    const RG_PixelOps *ops;
    rg_pixel fg=0,bg=0;
    if(!pal_ddi_policy_valid(m) || !rg_brush_valid(b) ||
       (fmt!=m->format && fmt!=RG_FMT_INDEX1)) return 0;
    ops=rg_pixel_ops_for_format(m->format);
    /* Cached private objects carry display-format color fields. */
    if(b->foreground>ops->mask || b->background>ops->mask) return 0;
    if(b->style==RG_BRUSH_PATTERN) {
        if(b->pattern_depth==1u &&
           !pal_ddi_draw_colors(m->format,mode,&fg,&bg)) return 0;
        return pal_object_resolve_tile(b,m->format,fmt,fg,bg,m->mono,m->context);
    }
    if(fmt==RG_FMT_INDEX1) {
        if(b->style==RG_BRUSH_SOLID) {
            if((b->tile[0]&0xff000000UL)==PAL_SOLID_RGB_TAG)
                return pal_object_rgb_dither(b);
            return mono_color(m,&b->foreground);
        }
        if(b->style==RG_BRUSH_HATCHED)
            return mono_color(m,&b->foreground) && mono_color(m,&b->background);
    }
    return 1;
}

int pal_ddi_brush_resolve(const PAL_ObjectPolicy *m,RG_PixelFormat fmt,
    const RG_Brush *b,const PAL_DDIDrawMode *mode,RG_Brush *out)
{
    RG_Brush t;
    if(!b || !out) return 0;
    t=*b;
    if(!pal_ddi_brush_resolve_inplace(m,fmt,&t,mode)) return 0;
    *out=t; return 1;
}
