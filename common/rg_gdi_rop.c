#include "rg_gdi_rop.h"
#include "rg_cursor.h"
#include "rg_objects.h"
#include <string.h>

/* Four bitwise minterms evaluate all storage bits in parallel. */
static rg_pixel binary(unsigned truth, rg_pixel s, rg_pixel d)
{
    rg_pixel out=0;
    if (truth & 1u) out |= ~s & ~d;
    if (truth & 2u) out |= ~s & d;
    if (truth & 4u) out |= s & ~d;
    if (truth & 8u) out |= s & d;
    return out;
}

rg_pixel rg_gdi_rop3_pixel(unsigned rop3, rg_pixel pattern,
                           rg_pixel source, rg_pixel dest, rg_pixel mask)
{
    return ((~pattern & binary(rop3 & 15u,source,dest)) |
            (pattern & binary((rop3 >> 4) & 15u,source,dest))) & mask;
}

rg_pixel rg_gdi_rop2_pixel(unsigned rop2, rg_pixel pen,
                           rg_pixel dest, rg_pixel mask)
{
    if (rop2 < 1u || rop2 > 16u) return dest & mask;
    return binary(rop2-1u,pen,dest) & mask;
}

rg_u8 rg_gdi_rop3_byte(unsigned rop3, rg_u8 pattern,
                      rg_u8 source, rg_u8 dest)
{
    return (rg_u8)rg_gdi_rop3_pixel(rop3,pattern,source,dest,255UL);
}

unsigned rg_gdi_rop3_code(unsigned long win_rop)
{
    return (unsigned)((win_rop >> 16) & 255UL);
}

int rg_gdi_rop3_to_rop2(unsigned rop3)
{
    unsigned lo = rop3 & 15U;
    if (((rop3 >> 4) & 15U) != lo) return -1;
    return (int)lo;
}

rg_u8 rg_gdi_rop2_byte(unsigned rop2, rg_u8 pen, rg_u8 dest)
{
    /* Common byte transfers need no wide pixel arithmetic on Win16. */
    switch(rop2) {
    case 1u: return 0;
    case 7u: return (rg_u8)(pen^dest);
    case 9u: return (rg_u8)(pen&dest);
    case 11u: return dest;
    case 13u: return pen;
    case 15u: return (rg_u8)(pen|dest);
    case 16u: return 255u;
    default: return (rg_u8)rg_gdi_rop2_pixel(rop2,pen,dest,255UL);
    }
}

/* A storage accelerator, not a second GDI renderer. ROP truth tables
 * operate on bit planes without unpacking them into pixel colors.
 * Ordinary mono storage is already a single plane. */
#define PLANE_CHUNK 128u
static unsigned plane_count(const RG_Device *d)
{
    if(d->ops.pixel!=rg_software_pixel || !d->surface.pixel_ops) return 0;
    if(d->surface.format==RG_FMT_INDEX1) return 1;
    if(d->read_plane && d->write_plane)
        return d->surface.pixel_ops->bits_per_pixel;
    return 0;
}
static void plane_read_row(RG_Device *d,unsigned p,unsigned y,unsigned at,
                           rg_u8 *out,unsigned n)
{
    rg_offset off=(rg_offset)y*d->surface.stride+at;
    if(d->read_plane) d->read_plane(d->vram_context,p,y,at,out,n);
    else if(d->read_block) d->read_block(d->vram_context,off,out,n);
    else while(n--) *out++=rg_read_byte(d,off++);
}
static void plane_write_row(RG_Device *d,unsigned p,unsigned y,unsigned at,
                            const rg_u8 *in,unsigned n)
{
    rg_offset off=(rg_offset)y*d->surface.stride+at;
    if(d->write_plane) d->write_plane(d->vram_context,p,y,at,in,n);
    else if(d->write_block) d->write_block(d->vram_context,off,in,n);
    else while(n--) rg_write_byte(d,off++,*in++);
}
/* Read only real source bytes. A shifted edge can request a virtual byte
 * just before or after the row, whose bits are clipped at the destination. */
static void plane_aligned(RG_Device *d,unsigned p,unsigned y,long x,
                          rg_u8 *out,unsigned n)
{
    long at=x/8L;
    unsigned shift,skip=0,take,i,limit=(d->surface.width+7u)/8u;
    if(x<0 && x%8L) --at;
    shift=(unsigned)(x-at*8L);
    take=n+(shift!=0);
    memset(out,0,take);
    if(at<0) { skip=(unsigned)-at; at=0; }
    if(skip<take && (unsigned long)at<limit) {
        i=take-skip;
        if(i>limit-(unsigned)at) i=limit-(unsigned)at;
        plane_read_row(d,p,y,(unsigned)at,out+skip,i);
    }
    if(shift) for(i=0;i<n;++i)
        out[i]=(rg_u8)(((unsigned)out[i]<<shift)|(out[i+1]>>(8u-shift)));
}
int rg_gdi_plane_blit(RG_Device *dst,RG_Device *src,unsigned dx,unsigned dy,
                      unsigned sx,unsigned sy,unsigned w,unsigned h,
                      unsigned code,const RG_Brush *brush,rg_pixel solid,
                      rg_pixel text,rg_pixel background)
{
    unsigned dp=plane_count(dst),sp=src?plane_count(src):0,p,q,i,j,n,at;
    unsigned first=dx/8u,end=(dx+w+7u)/8u,edge_l=255u>>(dx&7u);
    unsigned edge_r=255u<<(7u-((dx+w-1u)&7u)),mask,pat,truth,y,done;
    int use_s=(code&0x33u)!=((code>>2)&0x33u);
    int use_d=(code&0x55u)!=((code>>1)&0x55u);
    int reverse=use_s && dst==src && dy==sy && dx>sx;
    rg_u8 sb[PLANE_CHUNK+1u],db[PLANE_CHUNK],tmp[PLANE_CHUNK+1u];
    if(!dp || (use_s && (!sp || (sp!=dp && sp!=1u && dp!=1u)))) return 0;
    if(!dst->read_plane && (!src || !src->read_plane)) return 0;
    if(code==0xaau) return 1;
    for(j=0;j<h;++j) {
        y=(use_s && dst==src && dy>sy)?h-j-1u:j;
        for(p=0;p<dp;++p) {
            pat=(solid&(1UL<<p))?255u:0u;
            if(brush) {
                pat=0;
                for(i=0;i<8u;++i)
                    if(RG_BRUSH_TILE_AT(brush,(int)i,(int)(dy+y))&(1UL<<p))
                        pat|=128u>>i;
            }
            truth=pat==255u?code>>4:code&15u;
            done=0;
            while(done<end-first) {
                n=end-first-done; if(n>PLANE_CHUNK) n=PLANE_CHUNK;
                at=reverse?end-done-n:first+done;
                if(use_s) {
                    long x=(long)sx+8L*at-dx;
                    if(dp==sp) plane_aligned(src,p,sy+y,x,sb,n);
                    else if(sp==1u) {
                        plane_aligned(src,0,sy+y,x,sb,n);
                        for(i=0;i<n;++i)
                            sb[i]=(rg_u8)(((background&(1UL<<p))?sb[i]:0u)|
                                ((text&(1UL<<p))?(rg_u8)~sb[i]:0u));
                    } else {
                        memset(sb,255,n);
                        for(q=0;q<sp;++q) {
                            plane_aligned(src,q,sy+y,x,tmp,n);
                            for(i=0;i<n;++i)
                                sb[i]&=(background&(1UL<<q))?tmp[i]:(rg_u8)~tmp[i];
                        }
                    }
                } else memset(sb,0,n);
                if(use_d) plane_read_row(dst,p,dy+y,at,db,n);
                else {
                    memset(db,0,n);
                    if(at==first && edge_l!=255u)
                        plane_read_row(dst,p,dy+y,at,db,1);
                    if(at+n==end && (edge_r&255u)!=255u)
                        plane_read_row(dst,p,dy+y,end-1u,db+n-1u,1);
                }
                for(i=0;i<n;++i) {
                    mask=255u;
                    if(at+i==first) mask&=edge_l;
                    if(at+i==end-1u) mask&=edge_r;
                    if(pat==0u || pat==255u) {
                        if(truth==RG_ROP_COPY) tmp[i]=sb[i];
                        else tmp[i]=rg_gdi_rop2_byte(truth+1u,sb[i],db[i]);
                    } else tmp[i]=rg_gdi_rop3_byte(code,(rg_u8)pat,sb[i],db[i]);
                    tmp[i]=(rg_u8)((tmp[i]&mask)|(db[i]&~mask));
                }
                plane_write_row(dst,p,dy+y,at,tmp,n);
                done+=n;
            }
        }
    }
    return 1;
}



int rg_gdi_pixel(RG_Device *dev, int x, int y, rg_pixel color,
                 unsigned rop2, rg_pixel *result)
{
    rg_pixel old, mask;
    if (!result || rop2>16u || !rg_pixel_valid(dev,x,y)) return 0;
    if (!rop2) return rg_get_pixel(dev,x,y,result);
    mask=dev->surface.pixel_ops->mask;
    if (color>mask || !dev->ops.pixel) return 0;
    if (rop2!=13u) {
        if (!rg_get_pixel(dev,x,y,&old)) return 0;
        color=rg_gdi_rop2_pixel(rop2,color,old,mask);
    }
    dev->ops.pixel(dev,x,y,color);
    *result=1UL;
    return 1;
}

int rg_gdi_scanlr(RG_Device *dev, int x, int y, rg_pixel color,
                  unsigned style, int *found)
{
    rg_pixel value;
    rg_offset row;
    const RG_PixelOps *ops;
    int at, step, match;
    if (!found || style>3u || !rg_pixel_valid(dev,x,y) ||
        color>dev->surface.pixel_ops->mask) return 0;
    /* The initialized surface and starting coordinate are validated once.
     * Each subsequent x is bounded by the loop; the row is invariant.
     * Keep format dispatch and byte-access guards, but avoid per-pixel
     * public API validation and repeated wide row multiplication. */
    ops=dev->surface.pixel_ops;
    row=(rg_offset)(unsigned)y*dev->surface.stride;
    step=(style&2u) ? -1 : 1;
    match=!!(style&1u);
    for (at=x; at>=0 && (unsigned)at<dev->surface.width; at+=step) {
        value=ops->get(dev,row,(unsigned)at);
        if ((value==color)==match) { *found=at; return 1; }
    }
    *found=-1;
    return 1;
}

/* Keep the usual fast loop for unobscured rows. Within an intersecting
 * cursor row, use saved pixels only where the AND/XOR masks cover them.
 * Transparent positions have no valid saved-under pixel. Clip in long
 * coordinates before converting the cursor's possibly negative origin. */
int rg_gdi_scanlr_cursor(RG_Device *dev, int x, int y, rg_pixel color,
                         unsigned style, const RG_Cursor *cursor,
                         int *found)
{
    long left, right, cy;
    int at, step, match, l, r;
    unsigned cx, byte, bit, row_index;
    const RG_PixelOps *ops;
    rg_offset row;
    rg_pixel value;
    if (!cursor || !cursor->visible || cursor->device!=dev)
        return rg_gdi_scanlr(dev,x,y,color,style,found);
    if (!found || style>3u || !rg_pixel_valid(dev,x,y) ||
        color>dev->surface.pixel_ops->mask) return 0;
    left=(long)cursor->x-cursor->hot_x;
    right=left+cursor->width;
    cy=(long)y-((long)cursor->y-cursor->hot_y);
    if (cy<0 || cy>=(long)cursor->height || right<=0 ||
        left>=(long)dev->surface.width ||
        ((style&2u)?left>x:right<=x))
        return rg_gdi_scanlr(dev,x,y,color,style,found);
    l=(int)(left<0?0:left);
    r=(int)(right>(long)dev->surface.width?dev->surface.width:right);
    /* The intersecting row ensures left >= -31. Index subtraction is
     * performed only inside [l,r), so cx is always within the mask. */
    ops=dev->surface.pixel_ops;
    row=(rg_offset)(unsigned)y*dev->surface.stride;
    row_index=(unsigned)cy;
    step=(style&2u)?-1:1;
    match=!!(style&1u);
    for (at=x;at>=0 && (unsigned)at<dev->surface.width;at+=step) {
        if (at>=l && at<r) {
            cx=(unsigned)((long)at-left);
            byte=row_index*4u+cx/8u;
            bit=0x80u>>(cx&7u);
            if (((cursor->and_bits[byte] & ~cursor->xor_bits[byte]) & bit)==0)
                value=cursor->saved[row_index*RG_CURSOR_MAX_WIDTH+cx];
            else value=ops->get(dev,row,(unsigned)at);
        } else value=ops->get(dev,row,(unsigned)at);
        if ((value==color)==match) { *found=at; return 1; }
    }
    *found=-1;
    return 1;
}
