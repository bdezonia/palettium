#include <string.h>
#include <limits.h>
#include "rg_cursor.h"

static int cursor_device_ok(RG_Device *d)
{
    return d && d->ops.pixel && d->surface.width && d->surface.height &&
      d->surface.pixel_ops &&
      d->surface.width<=32767u && d->surface.height<=32767u;
}
static unsigned bit_at(const rg_u8 *bits,unsigned stride,unsigned x,unsigned y)
{
    return ((unsigned)bits[y*stride+x/8u] >> (7u-(x&7u)))&1u;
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
/* The same packed row stream works for every <=8bpp format with
 * grouped storage and masked updates. Keep scalar/custom pixel routes
 * unchanged. No pointers to stack-local buffers cross timer callbacks. */
static int cursor_blocks(const RG_Device *d)
{
    return d->ops.pixel==rg_software_pixel && d->read_block &&
           d->write_block && d->write_masked_byte &&
           d->surface.pixel_ops->bits_per_pixel<=8u;
}
#define CURSOR_SAVE 0u
#define CURSOR_DRAW 1u
#define CURSOR_HIDE 2u
static void cursor_rows(RG_Cursor *c,unsigned operation)
{
    RG_Device *d=c->device;
    unsigned bits=d->surface.pixel_ops->bits_per_pixel,per=8u/bits;
    unsigned mask=(unsigned)d->surface.pixel_ops->mask;
    unsigned xx,yy,first,last,base,end,n,k,shift,take,pos;
    long ox=(long)c->x-c->hot_x,oy=(long)c->y-c->hot_y,l,r,sy;
    rg_offset row;
    rg_pixel old,value;
    l=ox<0L?-ox:0L; r=(long)d->surface.width-ox;
    if(r>(long)c->width) r=c->width;
    if(l>=r || r<=0L) return;
    first=(unsigned)l; last=(unsigned)r;
    for(yy=0;yy<c->height;++yy) {
        sy=oy+yy;
        if(sy<0L || sy>=(long)d->surface.height) continue;
        /* Trim transparent row edges and skip entirely transparent rows. */
        for(xx=first;xx<last && cursor_transparent(c,xx,yy);++xx) {}
        if(xx==last) continue;
        pos=xx;
        for(k=last;k>pos && cursor_transparent(c,k-1u,yy);--k) {}
        base=(unsigned)(ox+pos)/per; end=((unsigned)(ox+k-1u))/per+1u;
        row=(rg_offset)sy*d->surface.stride;
        if(operation==CURSOR_SAVE) {
            /* Align short block reads to a small byte group where possible,
             * without reading beyond the last real pixel byte. */
            base&=~3u;
            end=(end+3u)&~3u;
            n=(unsigned)((d->surface.width+per-1u)/per);
            if(end>n) end=n;
            d->read_block(d->vram_context,row+base,c->work,end-base);
            for(xx=pos;xx<k;++xx) {
                if(cursor_transparent(c,xx,yy)) continue;
                n=(unsigned)(ox+xx);
                shift=bits*(per-1u-n%per);
                c->saved[yy*RG_CURSOR_MAX_WIDTH+xx]=
                    (c->work[n/per-base]>>shift)&mask;
            }
            continue;
        }
        n=end-base;
        memset(c->work,0,n); memset(c->work_mask,0,n);
        for(xx=pos;xx<k;++xx) {
            if(cursor_transparent(c,xx,yy)) continue;
            old=c->saved[yy*RG_CURSOR_MAX_WIDTH+xx];
            value=cursor_value(c,xx,yy,old,mask);
            if(value==old) continue;
            if(operation==CURSOR_HIDE) value=old;
            take=(unsigned)(ox+xx);
            shift=bits*(per-1u-take%per);
            take=take/per-base;
            c->work[take]|=(rg_u8)(value<<shift);
            c->work_mask[take]|=(rg_u8)(mask<<shift);
        }
        for(k=0;k<n;) {
            if(c->work_mask[k]==255u) {
                for(take=1;k+take<n && c->work_mask[k+take]==255u;++take) {}
                d->write_block(d->vram_context,row+base+k,c->work+k,take);
                k+=take;
            } else {
                rg_write_masked_byte(d,row+base+k,c->work[k],c->work_mask[k]);
                ++k;
            }
        }
    }
}

/* The optional plane-row storage interface can apply the same AND/XOR
 * masks directly to eight pixels at a time. Keep saved[] in its public
 * raw-color representation for ScanLR. Only persistent scratch passes
 * across callbacks (Win16 timer may run on a foreign stack). */
static int cursor_planes(const RG_Device *d)
{
    return d->ops.pixel==rg_software_pixel && d->read_plane && d->write_plane;
}
static void cursor_plane_rows(RG_Cursor *c,int hide)
{
    RG_Device *d=c->device;
    long ox=(long)c->x-c->hot_x,oy=(long)c->y-c->hot_y,sy,l,r;
    unsigned first,last,base,n,xx,yy,p,i,k,bit,a,b,changed,head,tail;
    rg_pixel color;
    /* At most five plane bytes for a clipped, unaligned 32px cursor.
     * Four disjoint mask rows fit in the existing persistent workspace. */
    rg_u8 *and_row=c->work_mask, *xor_row=c->work_mask+8;
    rg_u8 *changed_row=c->work_mask+16, *restore_row=c->work_mask+24;
    l=ox<0L?-ox:0L; r=(long)d->surface.width-ox;
    if(r>(long)c->width) r=c->width;
    if(l>=r || r<=0L) return;
    last=(unsigned)r;
    for(yy=0;yy<c->height;++yy) {
        sy=oy+yy;
        if(sy<0L || sy>=(long)d->surface.height) continue;
        first=(unsigned)l;
        for(xx=first;xx<last && cursor_transparent(c,xx,yy);++xx) {}
        if(xx==last) continue;
        first=xx;
        for(k=last;k>first && cursor_transparent(c,k-1u,yy);--k) {}
        base=(unsigned)(ox+first)/8u;
        n=(unsigned)(ox+k-1u)/8u-base+1u;
        memset(and_row,255,n); memset(xor_row,0,n);
        for(xx=first;xx<k;++xx) {
            if(cursor_transparent(c,xx,yy)) continue;
            i=(unsigned)(ox+xx);
            bit=128u>>(i&7u); i=i/8u-base;
            if(!bit_at(c->and_bits,4u,xx,yy)) and_row[i]&=(rg_u8)~bit;
            if(bit_at(c->xor_bits,4u,xx,yy)) xor_row[i]|=(rg_u8)bit;
            if(!hide) c->saved[yy*RG_CURSOR_MAX_WIDTH+xx]=0;
        }
        for(p=0;p<d->surface.pixel_ops->bits_per_pixel;++p) {
            color=1UL<<p;
            if(!hide) {
                d->read_plane(d->vram_context,p,(unsigned)sy,base,c->work,n);
                for(xx=first;xx<k;++xx) {
                    i=(unsigned)(ox+xx);
                    bit=128u>>(i&7u); i=i/8u-base;
                    if(((~and_row[i]|xor_row[i])&bit) &&
                        (c->work[i]&bit))
                        c->saved[yy*RG_CURSOR_MAX_WIDTH+xx]|=color;
                }
                changed=0;
                for(i=0;i<n;++i) {
                    a=c->work[i]; b=(a&and_row[i])^xor_row[i];
                    if(a!=b) changed=1;
                    c->work[i]=(rg_u8)b;
                }
                if(changed) d->write_plane(d->vram_context,p,(unsigned)sy,base,c->work,n);
            } else {
                /* Restore only bits the cursor actually changed. Adjacent
                 * transparent pixels may have been drawn since show. */
                memset(changed_row,0,n);
                memset(restore_row,0,n);
                for(xx=first;xx<k;++xx) {
                    i=(unsigned)(ox+xx);
                    bit=128u>>(i&7u); i=i/8u-base;
                    if(!((~and_row[i]|xor_row[i])&bit)) continue;
                    a=(c->saved[yy*RG_CURSOR_MAX_WIDTH+xx]&color)?1u:0u;
                    b=(a && (and_row[i]&bit))!=!!(xor_row[i]&bit);
                    if(a==b) continue;
                    changed_row[i]|=(rg_u8)bit;
                    if(a) restore_row[i]|=(rg_u8)bit;
                }
                /* One row transaction per plane; read only when the
                 * changed span contains partial or untouched bytes. */
                for(head=0;head<n && !changed_row[head];++head) {}
                if(head==n) continue;
                for(tail=n;tail>head && !changed_row[tail-1u];--tail) {}
                for(i=head;i<tail && changed_row[i]==255u;++i) {}
                if(i==tail) {
                    d->write_plane(d->vram_context,p,(unsigned)sy,base+head,
                                   restore_row+head,tail-head);
                } else {
                    d->read_plane(d->vram_context,p,(unsigned)sy,base+head,
                                  c->work+head,tail-head);
                    for(i=head;i<tail;++i)
                        c->work[i]=(rg_u8)((c->work[i]&~changed_row[i])|
                                          restore_row[i]);
                    d->write_plane(d->vram_context,p,(unsigned)sy,base+head,
                                   c->work+head,tail-head);
                }
            }
        }
    }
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
    mask=d->surface.pixel_ops->mask;
    if(cursor_planes(d)) {
        cursor_plane_rows(c,1);
        c->visible=0; c->device=0;
        return;
    }
    if(cursor_blocks(d)) {
        cursor_rows(c,CURSOR_HIDE);
        c->visible=0; c->device=0;
        return;
    }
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
    unsigned xx,yy;
    long xpos,ypos;
    rg_pixel old,mask,value,*saved;
    if (!c || !c->has_shape || !cursor_device_ok(d)) return 0;
    if (c->visible) rg_cursor_hide(c);
    c->device=d;c->x=x;c->y=y;
    if(cursor_planes(d)) {
        cursor_plane_rows(c,0);
        c->visible=1;
        return 1;
    }
    if(cursor_blocks(d)) {
        cursor_rows(c,CURSOR_SAVE);
        c->visible=1;
        cursor_rows(c,CURSOR_DRAW);
        return 1;
    }
    mask=d->surface.pixel_ops->mask;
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
