#include "rg_color.h"

static rg_u8 expand5(rg_pixel v)
{
    return (rg_u8)((v << 3) | (v >> 2));
}
static rg_u8 expand6(rg_pixel v)
{
    return (rg_u8)((v << 2) | (v >> 4));
}
static int decode555(const RG_ColorModel *m, rg_pixel p, RG_RGBA *c)
{
    (void)m;
    c->red=expand5((p>>10)&31UL); c->green=expand5((p>>5)&31UL);
    c->blue=expand5(p&31UL); c->alpha=255;
    return 1;
}
static int decode565(const RG_ColorModel *m, rg_pixel p, RG_RGBA *c)
{
    (void)m;
    c->red=expand5((p>>11)&31UL); c->green=expand6((p>>5)&63UL);
    c->blue=expand5(p&31UL); c->alpha=255;
    return 1;
}
static int decode888(const RG_ColorModel *m, rg_pixel p, RG_RGBA *c)
{
    (void)m;
    c->red=(rg_u8)(p>>16); c->green=(rg_u8)(p>>8);
    c->blue=(rg_u8)p; c->alpha=255;
    return 1;
}
static int decode_argb(const RG_ColorModel *m, rg_pixel p, RG_RGBA *c)
{
    decode888(m,p,c); c->alpha=(rg_u8)(p>>24); return 1;
}
static int encode555(const RG_ColorModel *m,const RG_RGBA *c,rg_pixel *p)
{
    (void)m;
    *p=rg_rgb_pack(RG_FMT_RGB555,c->red,c->green,c->blue,c->alpha); return 1;
}
static int encode565(const RG_ColorModel *m,const RG_RGBA *c,rg_pixel *p)
{
    (void)m;
    *p=rg_rgb_pack(RG_FMT_RGB565,c->red,c->green,c->blue,c->alpha); return 1;
}
static int encode888(const RG_ColorModel *m,const RG_RGBA *c,rg_pixel *p)
{
    (void)m;
    *p=rg_rgb_pack(RG_FMT_RGB888,c->red,c->green,c->blue,c->alpha); return 1;
}
static int encode_argb(const RG_ColorModel *m,const RG_RGBA *c,rg_pixel *p)
{
    (void)m;
    *p=rg_rgb_pack(RG_FMT_ARGB8888,c->red,c->green,c->blue,c->alpha); return 1;
}
static int decode_index(const RG_ColorModel *m,rg_pixel p,RG_RGBA *c)
{
    if (!m->lookup(m->context,p,c)) return 0;
    c->alpha=255; return 1;
}
static int encode_index(const RG_ColorModel *m,const RG_RGBA *c,rg_pixel *p)
{
    RG_RGBA opaque=*c;
    opaque.alpha=255;
    return m->match(m->context,&opaque,p);
}
int rg_color_model_init(RG_ColorModel *m,RG_PixelFormat f,const void *context,
                        RG_ColorLookupFn lookup,RG_ColorMatchFn match)
{
    RG_ColorModel next;
    const RG_PixelOps *ops=rg_pixel_ops_for_format(f);
    if (!m || !ops) return 0;
    next.format=f; next.mask=ops->mask; next.context=context;
    next.lookup=lookup; next.match=match;
    switch (f) {
    case RG_FMT_INDEX1: case RG_FMT_INDEX2: case RG_FMT_INDEX4:
    case RG_FMT_INDEX8: case RG_FMT_INDEX16:
        if (!lookup || !match) return 0;
        next.decode=decode_index; next.encode=encode_index; break;
    case RG_FMT_RGB555: next.decode=decode555; next.encode=encode555; break;
    case RG_FMT_RGB565: next.decode=decode565; next.encode=encode565; break;
    case RG_FMT_RGB888: case RG_FMT_XRGB8888:
        next.decode=decode888; next.encode=encode888; break;
    case RG_FMT_ARGB8888: next.decode=decode_argb; next.encode=encode_argb; break;
    default: return 0;
    }
    if (next.decode!=decode_index && (lookup || match || context)) return 0;
    *m=next; return 1;
}
int rg_color_decode(const RG_ColorModel *m,rg_pixel p,RG_RGBA *c)
{
    RG_RGBA result;
    if (!m || !m->decode || !c || p>m->mask || !m->decode(m,p,&result)) return 0;
    *c=result; return 1;
}
int rg_color_encode(const RG_ColorModel *m,const RG_RGBA *c,rg_pixel *p)
{
    rg_pixel result;
    if (!m || !m->encode || !c || !p || !m->encode(m,c,&result) || result>m->mask) return 0;
    *p=result; return 1;
}
int rg_color_translate(const RG_ColorModel *src,const RG_ColorModel *dst,
                       rg_pixel p,rg_pixel *result)
{
    RG_RGBA c;
    return rg_color_decode(src,p,&c) && rg_color_encode(dst,&c,result);
}
static int table_lookup(const void *context,rg_pixel p,RG_RGBA *c)
{
    const RG_ColorTable *t=(const RG_ColorTable *)context;
    if (!t || !t->entries || t->count>256u || p>=t->count) return 0;
    *c=t->entries[(unsigned)p]; return 1;
}
static int table_match(const void *context,const RG_RGBA *c,rg_pixel *p)
{
    const RG_ColorTable *t=(const RG_ColorTable *)context;
    unsigned i, chosen=0;
    long dr,dg,db;
    unsigned long distance,best=~0UL;
    if (!t || !t->entries || !t->count || t->count>256u) return 0;
    for (i=0;i<t->count;++i) {
        dr=(long)c->red-t->entries[i].red;
        dg=(long)c->green-t->entries[i].green;
        db=(long)c->blue-t->entries[i].blue;
        distance=(unsigned long)(dr*dr+dg*dg+db*db);
        if (distance<best) { best=distance; chosen=i; }
    }
    *p=chosen; return 1;
}
int rg_color_model_table(RG_ColorModel *m,RG_PixelFormat f,const RG_ColorTable *t)
{
    const RG_PixelOps *ops=rg_pixel_ops_for_format(f);
    if (!ops || !t || !t->entries || !t->count || t->count>256u ||
        (rg_pixel)(t->count-1u)>ops->mask) return 0;
    return rg_color_model_init(m,f,t,table_lookup,table_match);
}
