#include <stddef.h>
#include "pal_planar_objects.h"

int pal_planar_draw_layout_ok(void)
{
    return sizeof(PAL_PlanarDrawMode)==12u &&
        offsetof(PAL_PlanarDrawMode,background_mode)==2u &&
        offsetof(PAL_PlanarDrawMode,background)==4u &&
        offsetof(PAL_PlanarDrawMode,text)==8u;
}

int pal_planar_draw_geometry(const PAL_PlanarDrawMode *m)
{
    return m && pal_planar_draw_layout_ok() &&
        m->rop2>=1u && m->rop2<=16u &&
        m->background_mode>=1u && m->background_mode<=2u;
}

static int profile(const RG_ColorModel *m)
{
    return m && m->format==RG_FMT_INDEX4 && m->mask==15UL;
}

int pal_planar_pen_realize(const RG_ColorModel *m,const PAL_LogicalPen *p,
                           RG_Pen *out)
{
    rg_pixel rgb,color=0;
    if(!profile(m) || !p || !out || !pal_object_layout_ok()) return 0;
    if(p->style!=RG_PEN_NULL &&
       !pal_fixed16_to_pixel(m,p->color,&rgb,&color)) return 0;
    return rg_pen_realize_physical(RG_FMT_INDEX4,p->style,p->width.x,color,out);
}

int pal_planar_brush_realize(const RG_ColorModel *m,const PAL_LogicalBrush *b,
                             unsigned ox,unsigned oy,RG_Brush *out)
{
    RG_Brush t;
    rg_pixel rgb,color=0,bg=0;
    if(!profile(m) || !b || !out || !pal_object_layout_ok() ||
       b->style>RG_BRUSH_HATCHED) return 0;
    if(b->style!=RG_BRUSH_HOLLOW &&
       !pal_fixed16_to_pixel(m,b->color,&rgb,&color)) return 0;
    if(b->style==RG_BRUSH_HATCHED) {
        if(b->background>15UL) return 0;
        bg=b->background;
    }
    if(!rg_brush_realize_physical(RG_FMT_INDEX4,b->style,color,bg,
                                  b->hatch,ox,oy,&t)) return 0;
    if(t.style==RG_BRUSH_SOLID) t.tile[0]=b->color|PAL_SOLID_RGB_TAG;
    *out=t; return 1;
}

static int mono_color(const RG_ColorModel *m,rg_pixel raw,RG_PhysicalColor *out)
{
    RG_RGBA c;
    if(!rg_color_decode(m,raw,&c)) return 0;
    *out=((unsigned)c.red+c.green+c.blue>=383u);
    return 1;
}

int pal_planar_pen_resolve(const RG_ColorModel *m,RG_PixelFormat fmt,
                           const RG_Pen *p,RG_Pen *out)
{
    RG_Pen t;
    if(!profile(m) || !out || !rg_pen_valid_for_format(p,RG_FMT_INDEX4) ||
       (fmt!=RG_FMT_INDEX4 && fmt!=RG_FMT_INDEX1)) return 0;
    t=*p;
    if(fmt==RG_FMT_INDEX1 && t.style!=RG_PEN_NULL &&
       !mono_color(m,t.color,&t.color)) return 0;
    *out=t; return 1;
}

/* Same ordered intensity coverage as the accepted INDEX8 mono path.
 * Preserve the exact intended RGB before nearest fixed16 mapping.
 * 765*64+382 fits unsigned 16-bit arithmetic. */
static int mono_solid(const RG_ColorModel *m,RG_Brush *b)
{
    static const unsigned char threshold[64]={
        0,32,8,40,2,34,10,42,48,16,56,24,50,18,58,26,
        12,44,4,36,14,46,6,38,60,28,52,20,62,30,54,22,
        3,35,11,43,1,33,9,41,51,19,59,27,49,17,57,25,
        15,47,7,39,13,45,5,37,63,31,55,23,61,29,53,21
    };
    unsigned sum,count,i;
    rg_pixel rgb=b->tile[0];
    if((rgb&0xff000000UL)!=PAL_SOLID_RGB_TAG)
        return mono_color(m,b->foreground,&b->foreground);
    sum=(unsigned)(rgb&255UL)+(unsigned)((rgb>>8)&255UL)+
        (unsigned)((rgb>>16)&255UL);
    count=(sum*64u+382u)/765u;
    if(!count || count==64u) {
        b->foreground=(count==64u); return 1;
    }
    b->style=RG_BRUSH_PATTERN; b->pattern_depth=1;
    b->phase_x=(8u-b->phase_x)&7u; b->phase_y=(8u-b->phase_y)&7u;
    for(i=0;i<64u;++i) b->tile[i]=(threshold[i]<count);
    return 1;
}

static int resolve_tile(const RG_ColorModel *m,RG_PixelFormat fmt,
                         RG_Brush *b,const PAL_PlanarDrawMode *mode)
{
    rg_pixel bg=0,fg=0;
    unsigned i;
    if(b->pattern_depth==1u) {
        if(!mode || !pal_planar_draw_layout_ok()) return 0;
        if(fmt==RG_FMT_INDEX4) {
            if(!pal_fixed16_draw_colors(mode->background,mode->text,&bg,&fg))
                return 0;
        } else {
            bg=mode->background; fg=mode->text;
            if(bg==15UL) bg=1;
            if(fg==15UL) fg=1;
            if(bg>1UL || fg>1UL) return 0;
        }
        for(i=0;i<64u;++i) b->tile[i]=(RG_PhysicalColor)(b->tile[i]?bg:fg);
    } else if(fmt==RG_FMT_INDEX1) {
        for(i=0;i<64u;++i)
            if(!mono_color(m,b->tile[i],&b->tile[i])) return 0;
    }
    b->pattern_depth=(fmt==RG_FMT_INDEX1?1u:4u);
    return 1;
}

int pal_planar_brush_resolve(const RG_ColorModel *m,RG_PixelFormat fmt,
                             const RG_Brush *b,const PAL_PlanarDrawMode *mode,
                             RG_Brush *out)
{
    RG_Brush t;
    RG_PixelFormat stored;
    if(!profile(m) || !out || !b ||
       (fmt!=RG_FMT_INDEX4 && fmt!=RG_FMT_INDEX1)) return 0;
    stored=b->style==RG_BRUSH_PATTERN && b->pattern_depth==1u?
        RG_FMT_INDEX1:RG_FMT_INDEX4;
    if(!rg_brush_valid_for_format(b,stored)) return 0;
    t=*b;
    if(t.style==RG_BRUSH_PATTERN) {
        if(!resolve_tile(m,fmt,&t,mode)) return 0;
    } else if(fmt==RG_FMT_INDEX1) {
        if(t.style==RG_BRUSH_SOLID && !mono_solid(m,&t)) return 0;
        if(t.style==RG_BRUSH_HATCHED &&
           (!mono_color(m,t.foreground,&t.foreground) ||
            !mono_color(m,t.background,&t.background))) return 0;
    }
    if(!rg_brush_valid_for_format(&t,fmt)) return 0;
    *out=t; return 1;
}
