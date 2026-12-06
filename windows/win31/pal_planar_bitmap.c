#include "pal_planar_bitmap.h"
#include "rg_planar4_codec.h"
#include <string.h>

int pal_planar_ddb_prepare(PAL_PlanarBitmap *p, const PAL_BITMAP16 *b)
{
    PAL_PlanarBitmap t;
    unsigned long per_plane, total, row, scans, inc, payload, last;
    if (!p || !b || !pal_ddi_bitmap_layout_ok() ||
        b->bmType != 0 || b->bmPlanes != 4 || b->bmBitsPixel != 1 ||
        b->bmWidth <= 0 || b->bmHeight <= 0 || b->bmWidthBytes <= 0 ||
        (b->bmWidthBytes & 1) || (b->bmBits >> 16) < 4UL ||
        (b->bmBits & 1UL)) return 0;
    if ((unsigned long)b->bmWidthBytes <
        ((unsigned long)b->bmWidth + 7UL)/8UL) return 0;
    row = 4UL*(unsigned long)b->bmWidthBytes;
    per_plane = (unsigned long)b->bmWidthBytes * (unsigned long)b->bmHeight;
    /* Positive signed 16-bit factors ensure 4*per_plane < 2^32. */
    total = 4UL*per_plane;
    if (b->bmWidthPlanes != per_plane) return 0;
    scans = (PAL_U16)b->bmScanSegment;
    inc = (PAL_U16)b->bmSegmentIndex;
    if (!inc) {
        if (total > 65536UL ||
            (b->bmBits & 65535UL) > 65536UL-total) return 0;
        scans = 0;
    } else {
        if (total <= 65536UL || (b->bmBits & 65535UL) ||
            (inc & 7UL) || !scans || scans >= (PAL_U16)b->bmHeight ||
            row > 65536UL || scans > 65536UL/row) return 0;
        payload = scans*row;
        if ((PAL_U16)b->bmFillBytes != 65536UL-payload) return 0;
        last = ((unsigned long)b->bmHeight-1UL)/scans;
        if (last > (65535UL-(b->bmBits>>16))/inc) return 0;
    }
    t.base=b->bmBits; t.plane_bytes=b->bmWidthPlanes;
    t.width=(PAL_U16)b->bmWidth; t.height=(PAL_U16)b->bmHeight;
    t.pitch=(PAL_U16)b->bmWidthBytes;
    t.scans=(PAL_U16)scans; t.increment=(PAL_U16)inc;
    t.cookie=0; t.read=0; t.write=0;
    *p=t;
    return 1;
}

int pal_planar_ddb_address(const PAL_PlanarBitmap *p, unsigned plane,
                           unsigned row, unsigned byte,
                           PAL_U16 *selector, PAL_U16 *within)
{
    unsigned long seg, off;
    if (!p || !selector || !within || plane>=4u ||
        row>=p->height || byte>=p->pitch) return 0;
    seg=p->base>>16;
    if (p->increment) {
        /* Huge: four plane rows per raster row, then next raster row. */
        seg+=(unsigned long)(row/p->scans)*p->increment;
        off=(4UL*(row%p->scans)+plane)*p->pitch+byte;
    } else {
        /* Small: public Win3.1 VGA reference is also row-interleaved.
         * Candidate private DDI RAM layout, pending native evidence. */
        off=(p->base&65535UL)+(4UL*row+plane)*p->pitch+byte;
    }
    if (seg>65535UL || off>65535UL) return 0;
    *selector=(PAL_U16)seg; *within=(PAL_U16)off;
    return 1;
}

/* Logical packed INDEX4 row stride is ceil(width/2). For odd widths
 * the low nibble of the last logical byte is padding, not a DDB pixel. */
static rg_u8 ddb_read(void *ctx, rg_offset pos)
{
    PAL_PlanarBitmap *p=(PAL_PlanarBitmap *)ctx;
    unsigned stride=(p->width+1u)/2u;
    unsigned y, k, plane, shift, mask, value=0;
    PAL_U16 seg, off;
    if (pos >= (rg_offset)stride*p->height) return 0;
    y=(unsigned)(pos/stride); k=(unsigned)(pos%stride);
    shift=6u-2u*(k&3u);
    mask=(2u*k+1u==p->width)?2u:3u;
    for (plane=0;plane<4u;++plane) {
        unsigned bits;
        if (!pal_planar_ddb_address(p,plane,y,k/4u,&seg,&off)) return 0;
        bits=(p->read(p->cookie,seg,off)>>shift)&mask;
        value|=((bits&2u)<<(plane+3u))|((bits&1u)<<plane);
    }
    return (rg_u8)value;
}

static void ddb_write_masked(void *ctx, rg_offset pos, rg_u8 value,rg_u8 logical_mask)
{
    PAL_PlanarBitmap *p=(PAL_PlanarBitmap *)ctx;
    unsigned stride=(p->width+1u)/2u;
    unsigned y, k, plane, shift, mask, keep, pmask;
    PAL_U16 seg, off;
    if (pos >= (rg_offset)stride*p->height) return;
    y=(unsigned)(pos/stride); k=(unsigned)(pos%stride);
    shift=6u-2u*(k&3u);
    mask=(2u*k+1u==p->width)?2u:3u;
    for (plane=0;plane<4u;++plane) {
        unsigned old, bits, updated;
        pmask=(((logical_mask>>(plane+3u))&2u)|((logical_mask>>plane)&1u))&mask;
        if(!pmask) continue;
        keep=~(pmask<<shift);
        if (!pal_planar_ddb_address(p,plane,y,k/4u,&seg,&off)) return;
        old=p->read(p->cookie,seg,off);
        bits=((value>>(plane+3u))&2u)|((value>>plane)&1u);
        updated=(old&keep)|((bits&pmask)<<shift);
        if (old!=updated) p->write(p->cookie,seg,off,(rg_u8)updated);
    }
}

static void ddb_write(void *ctx,rg_offset pos,rg_u8 value)
{
    ddb_write_masked(ctx,pos,value,255u);
}

/* Complete groups share the same codec as VGA VRAM. Process at most
 * one logical row at a time, so neither plane padding nor a selector
 * boundary can be crossed by the inner loop. Scalar edges preserve
 * unused tail bits, including odd-width padding. */
static unsigned block_groups(const PAL_PlanarBitmap *p,unsigned x,unsigned n)
{
    unsigned end=p->width/8u*4u;
    if((x&3u) || x>=end) return 0;
    if(n>end-x) n=end-x;
    return n/4u;
}
static void ddb_read_block(void *ctx,rg_offset pos,rg_u8 *out,unsigned n)
{
    PAL_PlanarBitmap *p=(PAL_PlanarBitmap *)ctx;
    unsigned stride=(p->width+1u)/2u,y,x,g,groups,plane;
    PAL_U16 sel,off;
    rg_offset cap=(rg_offset)stride*p->height;
    if(!out || pos>cap || (rg_offset)n>cap-pos) return;
    while(n) {
        y=(unsigned)(pos/stride); x=(unsigned)(pos%stride);
        groups=block_groups(p,x,n);
        if(!groups) { *out++=ddb_read(p,pos++); --n; continue; }
        memset(out,0,groups*4u);
        for(plane=0;plane<4u;++plane) {
            if(!pal_planar_ddb_address(p,plane,y,x/4u,&sel,&off)) return;
            for(g=0;g<groups;++g)
                rg_planar4_merge(out+4u*g,plane,p->read(p->cookie,sel,(PAL_U16)(off+g)));
        }
        pos+=(rg_offset)groups*4UL; out+=groups*4u; n-=groups*4u;
    }
}
static void ddb_write_block(void *ctx,rg_offset pos,const rg_u8 *in,unsigned n)
{
    PAL_PlanarBitmap *p=(PAL_PlanarBitmap *)ctx;
    unsigned stride=(p->width+1u)/2u,y,x,g,groups,plane;
    PAL_U16 sel,off;
    rg_offset cap=(rg_offset)stride*p->height;
    if(!in || pos>cap || (rg_offset)n>cap-pos) return;
    while(n) {
        y=(unsigned)(pos/stride); x=(unsigned)(pos%stride);
        groups=block_groups(p,x,n);
        if(!groups) { ddb_write(p,pos++,*in++); --n; continue; }
        for(plane=0;plane<4u;++plane) {
            if(!pal_planar_ddb_address(p,plane,y,x/4u,&sel,&off)) return;
            for(g=0;g<groups;++g)
                p->write(p->cookie,sel,(PAL_U16)(off+g),rg_planar4_extract(in+4u*g,plane));
        }
        pos+=(rg_offset)groups*4UL; in+=groups*4u; n-=groups*4u;
    }
}

static void ddb_read_plane(void *ctx,unsigned plane,unsigned row,
                           unsigned first,rg_u8 *out,unsigned n)
{
    PAL_PlanarBitmap *p=(PAL_PlanarBitmap *)ctx;
    PAL_U16 sel,off;
    unsigned limit=(p->width+7u)/8u;
    if(first>=limit || n>limit-first ||
       !pal_planar_ddb_address(p,plane,row,first,&sel,&off)) return;
    while(n--) *out++=p->read(p->cookie,sel,off++);
}
static void ddb_write_plane(void *ctx,unsigned plane,unsigned row,
                            unsigned first,const rg_u8 *in,unsigned n)
{
    PAL_PlanarBitmap *p=(PAL_PlanarBitmap *)ctx;
    PAL_U16 sel,off;
    unsigned limit=(p->width+7u)/8u;
    if(first>=limit || n>limit-first ||
       !pal_planar_ddb_address(p,plane,row,first,&sel,&off)) return;
    while(n--) p->write(p->cookie,sel,off++,*in++);
}

int pal_planar_ddb_bind(PAL_PlanarBitmap *p, RG_Device *d,
                       const PAL_BITMAP16 *b, void *cookie,
                       PAL_DDBRead read, PAL_DDBWrite write)
{
    PAL_PlanarBitmap t;
    RG_VramOps ops;
    rg_offset stride;
    if (!p || !d || !read || !write || !pal_planar_ddb_prepare(&t,b)) return 0;
    t.cookie=cookie; t.read=read; t.write=write;
    stride=(t.width+1u)/2u;
    ops.read_byte=ddb_read; ops.write_byte=ddb_write;
    if (!rg_init_vram(d,t.width,t.height,stride,stride*t.height,
                      RG_FMT_INDEX4,ops,p)) return 0;
    *p=t;
    d->read_block=ddb_read_block; d->write_block=ddb_write_block;
    d->write_masked_byte=ddb_write_masked;
    d->read_plane=ddb_read_plane; d->write_plane=ddb_write_plane;
    return 1;
}
