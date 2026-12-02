#include "rg_color_blit.h"
#include "rg_gdi_rop.h"
typedef struct RG_Translation {
    const RG_ColorModel *source,*dest;
} RG_Translation;
static int convert(const void *context,rg_pixel from,rg_pixel *to)
{
    const RG_Translation *t=(const RG_Translation *)context;
    return rg_color_translate(t->source,t->dest,from,to);
}
int rg_color_blit(RG_Device *dst, RG_Device *src,
                  int dx,int dy,int sx,int sy,int width,int height,
                  unsigned long win_rop,rg_pixel solid,const RG_Brush *tile,
                  const RG_ColorModel *source,const RG_ColorModel *dest)
{
    unsigned code=rg_gdi_rop3_code(win_rop);
    RG_Translation t;
    if ((code&0x33u)==((code>>2)&0x33u))
        return rg_gdi_blit_translated(dst,src,dx,dy,sx,sy,width,height,
                                     win_rop,solid,tile,0,0);
    if (!dst || !src || !source || !dest || !source->decode || !dest->encode ||
        !src->surface.pixel_ops || !dst->surface.pixel_ops ||
        source->format!=src->surface.format || dest->format!=dst->surface.format ||
        source->mask!=src->surface.pixel_ops->mask ||
        dest->mask!=dst->surface.pixel_ops->mask) return 0;
    t.source=source; t.dest=dest;
    return rg_gdi_blit_translated(dst,src,dx,dy,sx,sy,width,height,
                                 win_rop,solid,tile,convert,&t);
}
