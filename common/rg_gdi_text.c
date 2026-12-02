#include <limits.h>
#include "rg_gdi_text.h"

/* A specialized fill takes precedence. A default software fill must not
 * bypass a pixel-only hardware override (or a pixel-only adapter). */
static RG_FillFn text_fill_op(RG_Device *dev)
{
    if (dev->ops.fill == rg_software_fill && dev->ops.pixel &&
        dev->ops.pixel != rg_software_pixel) return 0;
    return dev->ops.fill;
}

static int text_clip(RG_Device *dev, const RG_Rect *user, RG_Rect *c)
{
    if (!dev || !c || (!dev->ops.pixel && !dev->ops.fill) ||
        !dev->surface.width || !dev->surface.height ||
        dev->surface.width > 32767u || dev->surface.height > 32767u ||
        !dev->surface.pixel_ops) return 0;
    c->left=0; c->top=0;
    c->right=(int)dev->surface.width;
    c->bottom=(int)dev->surface.height;
    if (user) {
        if (user->left>user->right || user->top>user->bottom) return 0;
        if (c->left<user->left) c->left=user->left;
        if (c->top<user->top) c->top=user->top;
        if (c->right>user->right) c->right=user->right;
        if (c->bottom>user->bottom) c->bottom=user->bottom;
    }
    return 1;
}
static int text_color_valid(RG_Device *dev, rg_pixel color)
{
    return (color & ~dev->surface.pixel_ops->mask)==0;
}
static void text_rect(RG_Device *dev, RG_FillFn fill, int l, int t,
                      int r, int b, rg_pixel color)
{
    int xx,yy;
    if (l>=r || t>=b) return;
    if (fill) {
        fill(dev,l,t,r-l,b-t,color);
        return;
    }
    for (yy=t;yy<b;++yy)
        for (xx=l;xx<r;++xx) dev->ops.pixel(dev,xx,yy,color);
}
int rg_gdi_text_fill(RG_Device *dev, RG_Rect rect,
                     const RG_Rect *user, rg_pixel color)
{
    RG_Rect c;
    if (!text_clip(dev,user,&c) || !text_color_valid(dev,color) ||
        rect.left>rect.right || rect.top>rect.bottom) return 0;
    if (c.left<rect.left) c.left=rect.left;
    if (c.top<rect.top) c.top=rect.top;
    if (c.right>rect.right) c.right=rect.right;
    if (c.bottom>rect.bottom) c.bottom=rect.bottom;
    text_rect(dev,text_fill_op(dev),c.left,c.top,c.right,c.bottom,
              color);
    return 1;
}
/* Glyph runs are already clipped. Use the selected raw storage row
 * operations only for the default software route; retain explicit hardware
 * overrides and the pixel-only fallback. */
static void text_run(RG_Device *dev, RG_FillFn fill,
                     const RG_PixelOps *ops, rg_offset row,
                     int l, int y, int r, rg_pixel color)
{
    unsigned x;
    if (ops) {
        if (ops->fill_row) ops->fill_row(dev,row,(unsigned)l,
                                       (unsigned)(r-l),color);
        else for (x=(unsigned)l;x<(unsigned)r;++x)
            ops->put(dev,row,x,color);
    } else text_rect(dev,fill,l,y,r,y+1,color);
}
int rg_gdi_text_glyph(RG_Device *dev, int x, int y,
                      const RG_Rect *user, const RG_Glyph *glyph,
                      RG_GlyphReadFn read_byte, void *context,
                      rg_pixel color)
{
    RG_Rect c;
    RG_FillFn fill;
    const RG_PixelOps *ops;
    long l,t,r,b;
    unsigned col,row,row_end,first,last,byte,limit,mask,start;
    int run;
    rg_u8 bits;
    rg_offset rel, fontrow, dstrow;
    if (!text_clip(dev,user,&c) || !glyph || !read_byte ||
        !text_color_valid(dev,color) || !glyph->width || !glyph->height ||
        glyph->width>128u || glyph->height>128u) return 0;
    /* The caller has already checked the callback's address range.
     * Guard the local offset math too (32-bit long on Win16). */
    if (glyph->offset > ULONG_MAX -
        (rg_offset)(((glyph->width+7u)/8u)*glyph->height)) return 0;
    if (c.left>=c.right || c.top>=c.bottom || x>=c.right ||
        y>=c.bottom || (long)x<=(long)c.left-(long)glyph->width ||
        (long)y<=(long)c.top-(long)glyph->height) return 1;
    l=x; t=y; r=l+(long)glyph->width; b=t+(long)glyph->height;
    if (l<c.left) l=c.left;
    if (t<c.top) t=c.top;
    if (r>c.right) r=c.right;
    if (b>c.bottom) b=c.bottom;
    if (l>=r || t>=b) return 1;
    /* Differences are bounded by glyph size; absolute coordinates remain
     * in the clipped surface, even at Win16 signed-coordinate limits. */
    first=(unsigned)(l-(long)x); last=(unsigned)(r-(long)x);
    fill=text_fill_op(dev);
    ops=0;
    if (fill==rg_software_fill && rg_pixel_valid(dev,(int)l,(int)t))
        ops=dev->surface.pixel_ops;
    fontrow=glyph->offset+(rg_offset)(first/8u)*glyph->height;
    dstrow=ops ? (rg_offset)t*dev->surface.stride : 0;
    row_end=(unsigned)(b-(long)y);
    for (row=(unsigned)(t-(long)y);row<row_end;++row) {
        run=0; start=0;
        col=first;
        rel=fontrow+row;
        while (col<last) {
            byte=col/8u;
            bits=read_byte(context,rel);
            limit=(byte+1u)*8u;
            if (limit>last) limit=last;
            if (limit<last) rel+=glyph->height;
            mask=0x80u>>(col&7u);
            for (;col<limit;++col,mask>>=1) {
                if (bits & mask) {
                    if (!run) { start=col; run=1; }
                } else if (run) {
                    text_run(dev,fill,ops,dstrow,x+(int)start,y+(int)row,
                             x+(int)col,color);
                    run=0;
                }
            }
        }
        if (run)
            text_run(dev,fill,ops,dstrow,x+(int)start,y+(int)row,
                     x+(int)last,color);
        if (ops && row+1u<row_end)
            dstrow+=dev->surface.stride;
    }
    return 1;
}
