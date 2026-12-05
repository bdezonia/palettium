#include <stddef.h>
#include "pal_ddi_objects.h"

/* These small policy functions are the ONLY profile-dependent object
 * code. Realization and resolution below do not know INDEX4/INDEX8. */
static int palette_fg(const void *ctx,PAL_U32 input,rg_pixel *out)
{
    rg_pixel rgb,physical;
    if(!rg_palette_color_info((const RG_Palette *)ctx,input,1,&rgb,&physical))
        return 0;
    *out=physical;return 1;
}
static int palette_bg(const void *ctx,PAL_U32 input,rg_pixel *out)
{
    unsigned physical;
    if(!pal_object_background((const RG_Palette *)ctx,input,&physical)) return 0;
    *out=physical;return 1;
}
static int fixed_fg(const void *ctx,PAL_U32 input,rg_pixel *out)
{
    rg_pixel rgb;
    return pal_fixed16_to_pixel((const RG_ColorModel *)ctx,input,&rgb,out);
}
static int fixed_bg(const void *ctx,PAL_U32 input,rg_pixel *out)
{
    (void)ctx;
    if(input>15UL) return 0;
    *out=input;return 1;
}
static int fixed_mono(const void *ctx,rg_pixel raw,unsigned *out)
{
    RG_RGBA c;
    if(!rg_color_decode((const RG_ColorModel *)ctx,raw,&c)) return 0;
    *out=((unsigned)c.red+c.green+c.blue>=383u);return 1;
}

int pal_ddi_policy_index8(PAL_ObjectPolicy *p,const RG_Palette *palette)
{
    if(!p || !palette || !palette->initialized) return 0;
    p->format=RG_FMT_INDEX8;p->context=palette;
    p->foreground=palette_fg;p->background=palette_bg;
    p->mono=pal_object_palette_mono;return 1;
}
int pal_ddi_policy_fixed16(PAL_ObjectPolicy *p,const RG_ColorModel *model)
{
    if(!p || !model || model->format!=RG_FMT_INDEX4 || model->mask!=15UL ||
       !model->decode || !model->encode) return 0;
    p->format=RG_FMT_INDEX4;p->context=model;
    p->foreground=fixed_fg;p->background=fixed_bg;p->mono=fixed_mono;return 1;
}
int pal_ddi_policy_valid(const PAL_ObjectPolicy *p)
{
    return p && p->context && p->foreground && p->background && p->mono &&
        p->format!=RG_FMT_INDEX1 && rg_pixel_ops_for_format(p->format)!=0;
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

int pal_ddi_pen_realize(const PAL_ObjectPolicy *m,const PAL_LogicalPen *p,RG_Pen *out)
{
    rg_pixel color=0;
    if(!pal_ddi_policy_valid(m) || !p || !out || !pal_object_layout_ok()) return 0;
    if(p->style!=RG_PEN_NULL && !m->foreground(m->context,p->color,&color))
        return 0;
    return rg_pen_realize_physical(m->format,p->style,p->width.x,color,out);
}

int pal_ddi_brush_realize(const PAL_ObjectPolicy *m,const PAL_LogicalBrush *b,
                             unsigned ox,unsigned oy,RG_Brush *out)
{
    RG_Brush t;
    rg_pixel color=0,bg=0;
    if(!pal_ddi_policy_valid(m) || !b || !out || !pal_object_layout_ok() ||
       b->style>RG_BRUSH_HATCHED) return 0;
    if(b->style!=RG_BRUSH_HOLLOW && !m->foreground(m->context,b->color,&color))
        return 0;
    if(b->style==RG_BRUSH_HATCHED && !m->background(m->context,b->background,&bg))
        return 0;
    if(!rg_brush_realize_physical(m->format,b->style,color,bg,
                                  b->hatch,ox,oy,&t)) return 0;
    if(t.style==RG_BRUSH_SOLID && !(b->color&0xff000000UL))
        t.tile[0]=b->color|PAL_SOLID_RGB_TAG;
    *out=t;return 1;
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

int pal_ddi_brush_resolve(const PAL_ObjectPolicy *m,RG_PixelFormat fmt,
    const RG_Brush *b,const PAL_DDIDrawMode *mode,RG_Brush *out)
{
    RG_Brush t;
    RG_PixelFormat stored;
    rg_pixel fg=0,bg=0;
    if(!pal_ddi_policy_valid(m) || !out || !b ||
       (fmt!=m->format && fmt!=RG_FMT_INDEX1)) return 0;
    stored=b->style==RG_BRUSH_PATTERN && b->pattern_depth==1u?
        RG_FMT_INDEX1:m->format;
    if(!rg_brush_valid_for_format(b,stored)) return 0;
    t=*b;
    if(t.style==RG_BRUSH_PATTERN) {
        if(t.pattern_depth==1u) {
            if(!mode || !pal_ddi_draw_layout_ok()) return 0;
            fg=mode->text;bg=mode->background;
        }
        if(!pal_object_resolve_tile(&t,m->format,fmt,fg,bg,m->mono,m->context))
            return 0;
    } else if(fmt==RG_FMT_INDEX1) {
        if(t.style==RG_BRUSH_SOLID) {
            if((t.tile[0]&0xff000000UL)==PAL_SOLID_RGB_TAG) {
                if(!pal_object_rgb_dither(&t)) return 0;
            } else if(!mono_color(m,&t.foreground)) return 0;
        }
        if(t.style==RG_BRUSH_HATCHED &&
           (!mono_color(m,&t.foreground) || !mono_color(m,&t.background)))
            return 0;
    }
    if(!rg_brush_valid_for_format(&t,fmt)) return 0;
    *out=t;return 1;
}
