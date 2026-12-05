#include "rg_objects.h"
#include <string.h>

static int rg_object_color(const RG_Palette *palette, rg_pixel logical,
                           RG_PhysicalColor *physical)
{
    rg_pixel effective, index;
    if (!rg_palette_color_info(palette, logical, 1, &effective, &index) ||
        index >= 256UL) return 0;
    *physical = (RG_PhysicalColor)index;
    return 1;
}

int rg_pen_realize(const RG_Palette *palette, unsigned style, int width,
                   rg_pixel logical_color, RG_Pen *out)
{
    RG_PhysicalColor physical=0;
    if (!palette || !out || style>RG_PEN_INSIDEFRAME ||
        (style!=RG_PEN_NULL && !rg_object_color(palette,logical_color,&physical))) return 0;
    return rg_pen_realize_physical(RG_FMT_INDEX8,style,width,physical,out);
}

int rg_brush_realize(const RG_Palette *palette, unsigned style,
                     rg_pixel logical_foreground, unsigned physical_background,
                     unsigned hatch, unsigned phase_x, unsigned phase_y,
                     RG_Brush *out)
{
    RG_PhysicalColor physical=0;
    if (!palette || !out || style>RG_BRUSH_HATCHED ||
        (style!=RG_BRUSH_HOLLOW && !rg_object_color(palette,logical_foreground,&physical))) return 0;
    return rg_brush_realize_physical(RG_FMT_INDEX8,style,physical,
                  physical_background,hatch,phase_x,phase_y,out);
}

int rg_pen_valid(const RG_Pen *pen)
{
    return pen && pen->signature == RG_PEN_SIGNATURE &&
           (pen->style == RG_PEN_SOLID || pen->style == RG_PEN_NULL) &&
           pen->width == 1u;
}

int rg_brush_valid(const RG_Brush *brush)
{
    return brush && brush->signature == RG_BRUSH_SIGNATURE &&
           brush->style <= RG_BRUSH_PATTERN &&
           (brush->style != RG_BRUSH_PATTERN || brush->pattern_depth == 1u ||
            brush->pattern_depth == 2u || brush->pattern_depth == 4u ||
            brush->pattern_depth == 8u || brush->pattern_depth == 16u ||
            brush->pattern_depth == 24u || brush->pattern_depth == 32u) &&
           brush->hatch <= 5u && brush->phase_x < 8u &&
           brush->phase_y < 8u;
}

int rg_pen_valid_for_format(const RG_Pen *pen, RG_PixelFormat format)
{
    const RG_PixelOps *ops=rg_pixel_ops_for_format(format);
    return ops && rg_pen_valid(pen) &&
        (pen->style==RG_PEN_NULL || pen->color<=ops->mask);
}

int rg_brush_valid_for_format(const RG_Brush *brush, RG_PixelFormat format)
{
    const RG_PixelOps *ops=rg_pixel_ops_for_format(format);
    unsigned i;
    if (!ops || !rg_brush_valid(brush)) return 0;
    if (brush->style==RG_BRUSH_PATTERN) {
        if (brush->pattern_depth!=ops->bits_per_pixel) return 0;
        for (i=0;i<64u;++i) if (brush->tile[i]>ops->mask) return 0;
        return 1;
    }
    return (brush->style==RG_BRUSH_HOLLOW || brush->foreground<=ops->mask) &&
           (brush->style!=RG_BRUSH_HATCHED || brush->background<=ops->mask);
}

int rg_pen_realize_physical(RG_PixelFormat format, unsigned style, int width,
                            rg_pixel color, RG_Pen *out)
{
    RG_Pen p;
    const RG_PixelOps *ops=rg_pixel_ops_for_format(format);
    if (!out || !ops || style>RG_PEN_INSIDEFRAME ||
        (style!=RG_PEN_NULL && color>ops->mask)) return 0;
    memset(&p,0,sizeof(p));
    p.signature=RG_PEN_SIGNATURE;
    p.style=style==RG_PEN_NULL?RG_PEN_NULL:RG_PEN_SOLID;
    p.width=1u;
    (void)width;
    if (style!=RG_PEN_NULL) p.color=(RG_PhysicalColor)color;
    *out=p;
    return 1;
}

int rg_brush_realize_physical(RG_PixelFormat format, unsigned style,
                              rg_pixel foreground, rg_pixel background,
                              unsigned hatch, unsigned phase_x,
                              unsigned phase_y, RG_Brush *out)
{
    RG_Brush b;
    const RG_PixelOps *ops=rg_pixel_ops_for_format(format);
    if (!out || !ops || style>RG_BRUSH_HATCHED ||
        (style!=RG_BRUSH_HOLLOW && foreground>ops->mask) ||
        (style==RG_BRUSH_HATCHED && (background>ops->mask || hatch>5u))) return 0;
    memset(&b,0,sizeof(b));
    b.signature=RG_BRUSH_SIGNATURE;
    b.style=(unsigned short)style;
    b.phase_x=(unsigned short)(phase_x&7u);
    b.phase_y=(unsigned short)(phase_y&7u);
    if (style!=RG_BRUSH_HOLLOW) b.foreground=(RG_PhysicalColor)foreground;
    if (style==RG_BRUSH_HATCHED) {
        b.background=(RG_PhysicalColor)background;
        b.hatch=(unsigned short)hatch;
    }
    *out=b;
    return 1;
}

int rg_brush_hatch_foreground(const RG_Brush *brush, int x, int y)
{
    unsigned xx, yy;
    if (!rg_brush_valid(brush) || brush->style != RG_BRUSH_HATCHED ||
        x < 0 || y < 0) return 0;
    xx = ((unsigned)x + brush->phase_x) & 7u;
    yy = ((unsigned)y + brush->phase_y) & 7u;
    switch (brush->hatch) {
    case 0: return yy == 0u;                 /* horizontal */
    case 1: return xx == 0u;                 /* vertical */
    case 2: return ((xx + yy) & 7u) == 0u; /* forward diagonal */
    case 3: return xx == yy;                 /* backward diagonal */
    case 4: return yy == 0u || xx == 0u;  /* cross */
    default: return ((xx + yy) & 7u) == 0u || xx == yy;
    }
}

static void rg_pattern_init(RG_Brush *candidate, unsigned depth,
                            unsigned phase_x, unsigned phase_y)
{
    memset(candidate,0,sizeof(*candidate));
    candidate->signature=RG_BRUSH_SIGNATURE;
    candidate->style=RG_BRUSH_PATTERN;
    candidate->pattern_depth=(unsigned short)depth;
    candidate->phase_x=(unsigned short)(phase_x&7u);
    candidate->phase_y=(unsigned short)(phase_y&7u);
}

int rg_brush_realize_pattern_physical(RG_PixelFormat format,
                                      const rg_pixel *tile,
                                      unsigned phase_x,unsigned phase_y,RG_Brush *out)
{
    RG_Brush candidate;
    const RG_PixelOps *ops=rg_pixel_ops_for_format(format);
    unsigned i;
    if (!out || !tile || !ops) return 0;
    rg_pattern_init(&candidate,ops->bits_per_pixel,phase_x,phase_y);
    for(i=0;i<64u;++i) {
        if(tile[i]>ops->mask) return 0;
        candidate.tile[i]=(RG_PhysicalColor)tile[i];
    }
    *out=candidate;
    return 1;
}

int rg_brush_capture_pattern(RG_Device *d,unsigned phase_x,
                             unsigned phase_y,RG_Brush *out)
{
    RG_Brush candidate;
    rg_pixel v;
    unsigned x,y;
    if(!d || !out || d->surface.width!=8u || d->surface.height!=8u ||
       !d->surface.pixel_ops) return 0;
    rg_pattern_init(&candidate,d->surface.pixel_ops->bits_per_pixel,phase_x,phase_y);
    for(y=0;y<8u;++y) for(x=0;x<8u;++x) {
        if(!rg_get_pixel(d,x,y,&v) || v>d->surface.pixel_ops->mask) return 0;
        candidate.tile[y*8u+x]=(RG_PhysicalColor)v;
    }
    *out=candidate;
    return 1;
}

int rg_brush_realize_pattern(unsigned depth, const rg_u8 *tile,
                             unsigned phase_x, unsigned phase_y, RG_Brush *out)
{
    RG_Brush candidate;
    unsigned i;
    if (!out || !tile || (depth!=1u && depth!=8u)) return 0;
    rg_pattern_init(&candidate,depth,phase_x,phase_y);
    for (i=0;i<64u;++i) {
        if (depth==1u && tile[i]>1u) return 0;
        candidate.tile[i]=tile[i];
    }
    *out=candidate;
    return 1;
}

rg_pixel rg_brush_pattern_pixel(const RG_Brush *brush, int x, int y)
{
    return RG_BRUSH_TILE_AT(brush,x,y);
}
