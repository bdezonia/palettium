#include "rg_gdi_rop.h"
#include "rg_cursor.h"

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
    return (rg_u8)rg_gdi_rop2_pixel(rop2,pen,dest,255UL);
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
