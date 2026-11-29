#include <string.h>
#include <limits.h>
#include "rg_cursor.h"

static int cursor_device_ok(RG_Device *d)
{
    return d && d->ops.pixel && d->surface.width && d->surface.height &&
      (d->surface.format==RG_FMT_INDEX1 ||
       d->surface.format==RG_FMT_INDEX8) &&
      d->surface.width<=32767u && d->surface.height<=32767u;
}
static unsigned bit_at(const rg_u8 *bits,unsigned stride,unsigned x,unsigned y)
{
    return ((unsigned)bits[(rg_offset)y*stride+x/8u] >> (7u-(x&7u)))&1u;
}
/* A transparent pixel needs neither saved-under storage nor video I/O.
 * For the other mask combinations, an unchanged output also needs no write. */
static int cursor_transparent(const RG_Cursor *c,unsigned x,unsigned y)
{
    return bit_at(c->and_bits,4u,x,y) && !bit_at(c->xor_bits,4u,x,y);
}
static rg_pixel cursor_value(const RG_Cursor *c,unsigned x,unsigned y,
                             rg_pixel old,rg_pixel mask)
{
    return (old & (bit_at(c->and_bits,4u,x,y)?mask:0UL)) ^
                  (bit_at(c->xor_bits,4u,x,y)?mask:0UL);
}
/* Test actual mask coverage, not the padded 32x32 wire rectangle.
 * Every nontransparent pixel is excluded even if its current color
 * happens to equal the underlying framebuffer value. */
int rg_cursor_intersects(const RG_Cursor *c,int x,int y,int w,int h)
{
    long l,t,r,b,ox,oy;
    unsigned xx,yy;
    if (!c || !c->visible || w<=0 || h<=0) return 0;
    ox=(long)c->x-c->hot_x; oy=(long)c->y-c->hot_y;
    l=(long)x-ox; t=(long)y-oy;
    r=l+w; b=t+h;
    if (l<0L) l=0L;
    if (t<0L) t=0L;
    if (r>(long)c->width) r=c->width;
    if (b>(long)c->height) b=c->height;
    if (l>=r || t>=b) return 0;
    for (yy=(unsigned)t;yy<(unsigned)b;++yy)
        for (xx=(unsigned)l;xx<(unsigned)r;++xx)
            if (!cursor_transparent(c,xx,yy)) return 1;
    return 0;
}
void rg_cursor_init(RG_Cursor *c)
{
    if (c) memset(c,0,sizeof(*c));
}
void rg_cursor_hide(RG_Cursor *c)
{
    unsigned xx,yy;
    long xpos,ypos;
    RG_Device *d;
    rg_pixel mask,old;
    if (!c || !c->visible || !c->device) return;
    d=c->device;
    mask=(1UL<<rg_pixel_bits(d->surface.format))-1UL;
    for (yy=0;yy<c->height;++yy) for (xx=0;xx<c->width;++xx) {
        if (cursor_transparent(c,xx,yy)) continue;
        old=c->saved[yy*RG_CURSOR_MAX_WIDTH+xx];
        if (cursor_value(c,xx,yy,old,mask)==old) continue;
        xpos=(long)c->x-(long)c->hot_x+(long)xx;
        ypos=(long)c->y-(long)c->hot_y+(long)yy;
        if (xpos>=0 && xpos<(long)d->surface.width &&
            ypos>=0 && ypos<(long)d->surface.height)
            d->ops.pixel(d,(int)xpos,(int)ypos,
                       old);
    }
    c->visible=0;
    c->device=0;
}
int rg_cursor_shape(RG_Cursor *c,const rg_u8 *and_mask,
                    const rg_u8 *xor_mask,unsigned width,unsigned height,
                    int hot_x,int hot_y)
{
    unsigned y,bytes=(width+7u)/8u;
    if (!c || !and_mask || !xor_mask || !width || !height ||
        width>RG_CURSOR_MAX_WIDTH || height>RG_CURSOR_MAX_HEIGHT)
        return 0;
#if INT_MAX > 32767
    /* Win16 int is already a signed WORD, so these checks would trigger
     * Watcom W124. Retain the 16-bit hotspot contract for 32-bit hosts. */
    if (hot_x < -32768 || hot_x > 32767 ||
        hot_y < -32768 || hot_y > 32767) return 0;
#endif
    /* Repeated SetCursor of the same shape must not flash a stationary
     * cursor. Compare packed mask rows, not pointer identity. */
    if (c->has_shape && c->width==width && c->height==height &&
        c->hot_x==hot_x && c->hot_y==hot_y) {
        for (y=0;y<height;++y)
            if (memcmp(c->and_bits+y*4u,and_mask+y*bytes,bytes) ||
                memcmp(c->xor_bits+y*4u,xor_mask+y*bytes,bytes)) break;
        if (y==height) return 1;
    }
    if (c->visible) rg_cursor_hide(c);
    memset(c->and_bits,0xFF,sizeof(c->and_bits));
    memset(c->xor_bits,0,sizeof(c->xor_bits));
    for (y=0;y<height;++y) {
        memcpy(c->and_bits+y*4u,and_mask+y*bytes,bytes);
        memcpy(c->xor_bits+y*4u,xor_mask+y*bytes,bytes);
    }
    c->width=width;c->height=height;c->hot_x=hot_x;c->hot_y=hot_y;
    c->has_shape=1;
    return 1;
}
int rg_cursor_show(RG_Cursor *c,RG_Device *d,int x,int y)
{
    unsigned xx,yy,bits_width;
    long xpos,ypos;
    rg_pixel old,mask,value,*saved;
    if (!c || !c->has_shape || !cursor_device_ok(d)) return 0;
    if (c->visible) rg_cursor_hide(c);
    c->device=d;c->x=x;c->y=y;
    bits_width=rg_pixel_bits(d->surface.format);
    mask=(1UL<<bits_width)-1UL;
    /* Read saved pixels before drawing ANY cursor pixels, so subsequent
     * overlapping moves/hides cannot read altered background values. */
    for (yy=0;yy<c->height;++yy) for (xx=0;xx<c->width;++xx) {
        if (cursor_transparent(c,xx,yy)) continue;
        xpos=(long)x-(long)c->hot_x+(long)xx;
        ypos=(long)y-(long)c->hot_y+(long)yy;
        /* The Win16 timer can use a foreign stack. Pass the persistent
         * saved-under slot, not a near pointer to an automatic variable,
         * across the pixel-read call. This is also valid on flat hosts. */
        saved=&c->saved[yy*RG_CURSOR_MAX_WIDTH+xx];
        *saved=0;
        if (xpos>=0 && xpos<(long)d->surface.width &&
            ypos>=0 && ypos<(long)d->surface.height &&
            !rg_get_pixel(d,(int)xpos,(int)ypos,saved)) {
            c->device=0;
            return 0;
        }
    }
    c->visible=1;
    for (yy=0;yy<c->height;++yy) for (xx=0;xx<c->width;++xx) {
        if (cursor_transparent(c,xx,yy)) continue;
        xpos=(long)x-(long)c->hot_x+(long)xx;
        ypos=(long)y-(long)c->hot_y+(long)yy;
        if (xpos<0 || xpos>=(long)d->surface.width ||
            ypos<0 || ypos>=(long)d->surface.height) continue;
        value=c->saved[yy*RG_CURSOR_MAX_WIDTH+xx];
        old=cursor_value(c,xx,yy,value,mask);
        if (old!=value) d->ops.pixel(d,(int)xpos,(int)ypos,old);
    }
    return 1;
}
int rg_cursor_move(RG_Cursor *c,int x,int y)
{
    RG_Device *d;
    if (!c) return 0;
    if (!c->visible) { c->x=x;c->y=y; return c->has_shape ? 1 : 0; }
    d=c->device;
    return rg_cursor_show(c,d,x,y);
}
