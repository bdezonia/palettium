#ifndef RG_PLANAR4_CODEC_H
#define RG_PLANAR4_CODEC_H
#include "rgfx.h"
/* One group = eight pixels, four logical packed bytes, one byte per
 * physical plane. Used by adapter block transfers, independent of
 * register selection, selector addressing or scanline organization. */
static void rg_planar4_merge(rg_u8 *out,unsigned plane,unsigned bits)
{
    unsigned k,shift;
    for(k=0;k<4u;++k) {
        shift=6u-2u*k;
        out[k]|=(rg_u8)((((bits>>shift)&2u)<<(plane+3u)) |
                         (((bits>>shift)&1u)<<plane));
    }
}
static rg_u8 rg_planar4_extract(const rg_u8 *in,unsigned plane)
{
    unsigned k,raw=0,v;
    for(k=0;k<4u;++k) {
        v=in[k];
        raw=(raw<<2)|((v>>(plane+3u))&2u)|((v>>plane)&1u);
    }
    return (rg_u8)raw;
}
#endif
