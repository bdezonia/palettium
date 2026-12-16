#include "rgfx.h"
#include <limits.h>
#include <string.h>

static rg_pixel get_packed(RG_Device *d, rg_offset row, unsigned x,
                           unsigned bits, unsigned per_byte)
{
    unsigned shift = (per_byte - 1U - x % per_byte) * bits;
    return (rg_read_byte(d, row + x / per_byte) >> shift) & ((1U << bits)-1U);
}
static void put_packed(RG_Device *d, rg_offset row, unsigned x, rg_pixel p,
                       unsigned bits, unsigned per_byte)
{
    unsigned shift = (per_byte - 1U - x % per_byte) * bits;
    rg_offset off = row + x / per_byte;
    rg_u8 mask = (rg_u8)(((1U << bits)-1U) << shift);
    rg_write_masked_byte(d,off,(rg_u8)(p<<shift),mask);
}
static rg_pixel get_bytes(RG_Device *d, rg_offset row, unsigned x,
                          unsigned count)
{
    unsigned i;
    rg_pixel p = 0;
    rg_offset off = row + (rg_offset)x * count;
    for (i=0; i<count; ++i) p |= (rg_pixel)rg_read_byte(d,off+i) << (8U*i);
    return p;
}
static void put_bytes(RG_Device *d, rg_offset row, unsigned x, rg_pixel p,
                      unsigned count)
{
    unsigned i;
    rg_offset off = row + (rg_offset)x * count;
    for (i=0; i<count; ++i) rg_write_byte(d,off+i,(rg_u8)(p >> (8U*i)));
}
#define PACKED_OPS(n,b,k) \
static rg_pixel get##n(RG_Device *d,rg_offset row,unsigned x) \
{ return get_packed(d,row,x,b,k); } \
static void put##n(RG_Device *d,rg_offset row,unsigned x,rg_pixel p) \
{ put_packed(d,row,x,p,b,k); }
PACKED_OPS(1,1U,8U)
PACKED_OPS(2,2U,4U)
PACKED_OPS(4,4U,2U)
#undef PACKED_OPS
static rg_pixel get8(RG_Device *d,rg_offset row,unsigned x)
{ return rg_read_byte(d,row+x); }
static void put8(RG_Device *d,rg_offset row,unsigned x,rg_pixel p)
{ rg_write_byte(d,row+x,(rg_u8)p); }
#define BYTE_OPS(n,k) \
static rg_pixel get##n(RG_Device *d,rg_offset row,unsigned x) \
{ return get_bytes(d,row,x,k); } \
static void put##n(RG_Device *d,rg_offset row,unsigned x,rg_pixel p) \
{ put_bytes(d,row,x,p,k); }
BYTE_OPS(16,2U)
BYTE_OPS(24,3U)
BYTE_OPS(32,4U)
#undef BYTE_OPS

static void fill8_row(RG_Device *,rg_offset,unsigned,unsigned,rg_pixel);
static void fill_packed_row(RG_Device *,rg_offset,unsigned,unsigned,rg_pixel);
static void blit_bytes_row(RG_Device *,RG_Device *,rg_offset,rg_offset,
                      unsigned,unsigned,unsigned,int,unsigned);
static void blit_packed_row(RG_Device *,RG_Device *,rg_offset,rg_offset,
                      unsigned,unsigned,unsigned,int,unsigned);
/* Formats with identical storage may share a table. Semantic format identity
 * remains in RG_Surface.format (INDEX16 is not RGB565, for example). */
static const RG_PixelOps ops1 = {1,1UL,get1,put1,fill_packed_row,blit_packed_row};
static const RG_PixelOps ops2 = {2,3UL,get2,put2,fill_packed_row,blit_packed_row};
static const RG_PixelOps ops4 = {4,15UL,get4,put4,fill_packed_row,blit_packed_row};
static const RG_PixelOps ops8 = {8,255UL,get8,put8,fill8_row,blit_bytes_row};
static const RG_PixelOps ops16 = {16,0xffffUL,get16,put16,0,blit_bytes_row};
static const RG_PixelOps ops24 = {24,0xffffffUL,get24,put24,0,blit_bytes_row};
static const RG_PixelOps ops32 = {32,0xffffffffUL,get32,put32,0,blit_bytes_row};
const RG_PixelOps *rg_pixel_ops_for_format(RG_PixelFormat f)
{
    switch (f) {
    case RG_FMT_INDEX1: return &ops1;
    case RG_FMT_INDEX2: return &ops2;
    case RG_FMT_INDEX4: return &ops4;
    case RG_FMT_INDEX8: return &ops8;
    case RG_FMT_INDEX16: case RG_FMT_RGB555: case RG_FMT_RGB565: return &ops16;
    case RG_FMT_RGB888: return &ops24;
    case RG_FMT_XRGB8888: case RG_FMT_ARGB8888: return &ops32;
    default: return 0;
    }
}
unsigned rg_pixel_bits(RG_PixelFormat f)
{
    const RG_PixelOps *ops = rg_pixel_ops_for_format(f);
    return ops ? ops->bits_per_pixel : 0;
}

rg_offset rg_min_stride(RG_PixelFormat f, unsigned width)
{
    unsigned bits = rg_pixel_bits(f);
    if (!bits || !width || (rg_offset)width > (ULONG_MAX - 7UL) / bits)
        return 0;
    return ((rg_offset)width * bits + 7UL) / 8UL;
}

static int setup(RG_Device *d, unsigned w, unsigned h, rg_offset stride,
                 rg_offset capacity, RG_PixelFormat f)
{
    rg_offset row = rg_min_stride(f, w);
    if (!d || !row || !h || w > (unsigned)INT_MAX ||
        h > (unsigned)INT_MAX || stride < row || !capacity ||
        (rg_offset)(h - 1) > (ULONG_MAX - row) / stride ||
        ((rg_offset)(h - 1) * stride + row) > capacity)
        return 0;
    d->surface.width = w; d->surface.height = h;
    d->surface.stride = stride; d->surface.capacity = capacity;
    d->surface.format = f;
    d->surface.pixel_ops = rg_pixel_ops_for_format(f);
    d->card_data = 0;
    d->read_block = 0; d->write_block = 0; d->write_masked_byte=0;
    d->read_plane=0; d->write_plane=0;
    d->ops.pixel = rg_software_pixel; d->ops.line = rg_software_line;
    d->ops.fill = rg_software_fill; d->ops.blit = rg_software_blit;
    return 1;
}

int rg_init(RG_Device *d, rg_u8 *pixels, unsigned w, unsigned h,
            rg_offset stride, rg_offset capacity, RG_PixelFormat f)
{
    size_t object_capacity = (size_t)capacity;
    /* A flat/near buffer must fit the compiler's object-size type.
     * Check the round trip: on a narrower size_t it loses high bits,
     * on a same-width or wider size_t it is exact. Larger VRAM must
     * use the offset-based callback interface. */
    if (!pixels || (rg_offset)object_capacity != capacity ||
        !setup(d, w, h, stride, capacity, f)) return 0;
    d->surface.pixels = pixels;
    d->vram.read_byte = 0; d->vram.write_byte = 0;
    d->vram_context = 0;
    return 1;
}

int rg_init_vram(RG_Device *d, unsigned w, unsigned h, rg_offset stride,
                 rg_offset capacity, RG_PixelFormat f, RG_VramOps v, void *ctx)
{
    if (!v.read_byte || !v.write_byte ||
        !setup(d, w, h, stride, capacity, f)) return 0;
    d->surface.pixels = 0; d->vram = v; d->vram_context = ctx;
    return 1;
}

rg_u8 rg_read_byte(RG_Device *d, rg_offset off)
{
    if (!d || off >= d->surface.capacity) return 0;
    if (d->surface.pixels) return d->surface.pixels[off];
    if (d->vram.read_byte) return d->vram.read_byte(d->vram_context, off);
    return 0;
}
void rg_write_byte(RG_Device *d, rg_offset off, rg_u8 v)
{
    if (!d || off >= d->surface.capacity) return;
    if (d->surface.pixels) d->surface.pixels[off] = v;
    else if (d->vram.write_byte) d->vram.write_byte(d->vram_context, off, v);
}

void rg_write_masked_byte(RG_Device *d,rg_offset off,rg_u8 value,rg_u8 mask)
{
    if(!d || off>=d->surface.capacity || !mask) return;
    if(mask==255u) rg_write_byte(d,off,value);
    else if(d->write_masked_byte)
        d->write_masked_byte(d->vram_context,off,value,mask);
    else rg_write_byte(d,off,(rg_u8)((rg_read_byte(d,off)&~mask)|(value&mask)));
}

int rg_pixel_valid(RG_Device *d, int x, int y)
{
    return d && d->surface.capacity &&
           (d->surface.pixels || (d->vram.read_byte && d->vram.write_byte)) &&
           d->surface.pixel_ops && x >= 0 && y >= 0 &&
           (unsigned)x < d->surface.width && (unsigned)y < d->surface.height;
}
int rg_get_pixel(RG_Device *d, int x, int y, rg_pixel *v)
{
    if (!v || !rg_pixel_valid(d, x, y)) return 0;
    *v = d->surface.pixel_ops->get(d, (rg_offset)(unsigned)y *
                                  d->surface.stride, (unsigned)x);
    return 1;
}
int rg_put_pixel(RG_Device *d, int x, int y, rg_pixel value)
{
    if (!rg_pixel_valid(d, x, y)) return 0;
    d->surface.pixel_ops->put(d, (rg_offset)(unsigned)y * d->surface.stride,
                             (unsigned)x, value & d->surface.pixel_ops->mask);
    return 1;
}

rg_pixel rg_rgb_pack(RG_PixelFormat f, rg_u8 r, rg_u8 g, rg_u8 b, rg_u8 a)
{
    switch (f) {
    case RG_FMT_RGB555: return ((rg_pixel)(r >> 3) << 10) |
                               ((rg_pixel)(g >> 3) << 5) | (b >> 3);
    case RG_FMT_RGB565: return ((rg_pixel)(r >> 3) << 11) |
                               ((rg_pixel)(g >> 2) << 5) | (b >> 3);
    case RG_FMT_RGB888: case RG_FMT_XRGB8888:
        return ((rg_pixel)r << 16) | ((rg_pixel)g << 8) | b;
    case RG_FMT_ARGB8888:
        return ((rg_pixel)a << 24) | ((rg_pixel)r << 16) |
               ((rg_pixel)g << 8) | b;
    default: return 0;
    }
}

void rg_software_pixel(RG_Device *d, int x, int y, rg_pixel p)
{
    (void)rg_put_pixel(d, x, y, p);
}
void rg_software_line(RG_Device *d, int x0, int y0, int x1, int y1, rg_pixel p)
{
    long x = x0, y = y0, tx = x1, ty = y1;
    long dx = tx > x ? tx - x : x - tx;
    long dy = ty > y ? ty - y : y - ty;
    long sx = x < tx ? 1 : -1, sy = y < ty ? 1 : -1;
    long err = dx - dy, e2;
    rg_offset i, steps = (rg_offset)(dx > dy ? dx : dy) + 1UL;
    if (!d || steps > 65536UL) return;
    for (i = 0; i < steps; ++i) {
        rg_software_pixel(d, (int)x, (int)y, p);
        if (x == tx && y == ty) break;
        e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x += sx; }
        if (e2 < dx) { err += dx; y += sy; }
    }
}
/* Preserve the established byte-addressable fast path. */
static void fill8_row(RG_Device *d,rg_offset row,unsigned x,unsigned n,rg_pixel p)
{
    rg_offset off = row + x;
    unsigned i;
    if (off >= d->surface.capacity || n > d->surface.capacity - off) return;
    if (d->surface.pixels) memset(d->surface.pixels+off,(rg_u8)p,n);
    else if (d->write_block && (n>=32u ||
             (n>=4u && d->surface.pixel_ops->bits_per_pixel<8u))) {
        rg_u8 chunk[128];
        unsigned take;
        memset(chunk,(rg_u8)p,n<sizeof(chunk)?n:sizeof(chunk));
        while(n) {
            take=n>sizeof(chunk)?(unsigned)sizeof(chunk):n;
            d->write_block(d->vram_context,off,chunk,take);
            off+=take; n-=take;
        }
    } else if (d->vram.write_byte)
        for (i=0; i<n; ++i) d->vram.write_byte(d->vram_context,off+i,(rg_u8)p);
}
/* Fill complete packed bytes without read/modify/write for each pixel.
 * At most two boundary bytes need preserving. The same code handles
 * 1, 2 and 4 bit packed pixels; no platform-specific storage assumptions. */
static void fill_packed_row(RG_Device *d,rg_offset row,unsigned x,
                            unsigned n,rg_pixel p)
{
    unsigned bits=d->surface.pixel_ops->bits_per_pixel, per=8u/bits;
    unsigned pattern=(unsigned)p & (unsigned)d->surface.pixel_ops->mask;
    unsigned k,first,take,mask;
    rg_offset off=row+x/per;
    for(k=bits;k<8u;k*=2u) pattern |= pattern<<k;
    while(n) {
        first=x%per;
        if(!first && n>=per) {
            take=n/per;
            /* off is already a byte address; the byte fill adds zero. */
            fill8_row(d,off,0,take,(rg_pixel)pattern);
            x+=take*per; n-=take*per; off+=take;
        } else {
            take=per-first;
            if(take>n) take=n;
            mask=(255u>>(first*bits)) & (255u<<(8u-(first+take)*bits));
            rg_write_masked_byte(d,off,(rg_u8)pattern,(rg_u8)mask);
            x+=take; n-=take; ++off;
        }
    }
}
void rg_software_fill(RG_Device *d, int x, int y, int w, int h, rg_pixel p)
{
    long l = x, t = y, r = l + (long)w, b = t + (long)h, xx, yy;
    if (!d || w <= 0 || h <= 0) return;
    if (l < 0) l = 0;
    if (t < 0) t = 0;
    if (r > (long)d->surface.width) r = d->surface.width;
    if (b > (long)d->surface.height) b = d->surface.height;
    if (l >= r || t >= b) return;
    if (d->surface.pixel_ops && d->surface.pixel_ops->fill_row) {
        for (yy=t; yy<b; ++yy)
            d->surface.pixel_ops->fill_row(d,(rg_offset)yy*d->surface.stride,
                                          (unsigned)l,(unsigned)(r-l),p);
        return;
    }
    for (yy = t; yy < b; ++yy)
        for (xx = l; xx < r; ++xx) rg_software_pixel(d, (int)xx, (int)yy, p);
}
static rg_pixel rop_apply(rg_pixel s, rg_pixel d, unsigned rop, rg_pixel mask)
{
    rg_pixel v = 0;
    if (rop & 1U) v |= ~s & ~d;
    if (rop & 2U) v |= ~s & d;
    if (rop & 4U) v |= s & ~d;
    if (rop & 8U) v |= s & d;
    return v & mask;
}
/* Bounded scratch, no allocation. Snapshot each source chunk before writing;
 * caller chooses reverse chunk order for overlapping rightward copies. */
static void blit_blocks(RG_Device *dst, RG_Device *src, rg_offset d,
                        rg_offset s, rg_offset count, int reverse,
                        unsigned rop, int uses_source, int uses_dest,
                        unsigned shift)
{
    rg_u8 sb[128], db[128];
    rg_offset done=0, k;
    unsigned n,i,limit=(unsigned)sizeof(db)-(shift!=0u);
    while (done<count) {
        n=count-done>limit?limit:(unsigned)(count-done);
        k=reverse?count-done-n:done;
        if (rop==RG_ROP_COPY && !shift) {
            if (src->surface.pixels) memcpy(db,src->surface.pixels+s+k,n);
            else src->read_block(src->vram_context,s+k,db,n);
        } else {
            if (uses_source) {
                unsigned take=n+(shift!=0u);
                if (src->surface.pixels) memcpy(sb,src->surface.pixels+s+k,take);
                else src->read_block(src->vram_context,s+k,sb,take);
                if(shift) for(i=0;i<n;++i)
                    sb[i]=(rg_u8)(((unsigned)sb[i]<<shift) |
                                  ((unsigned)sb[i+1u]>>(8u-shift)));
            } else memset(sb,0,n);
            if (uses_dest) {
                if (dst->surface.pixels) memcpy(db,dst->surface.pixels+d+k,n);
                else dst->read_block(dst->vram_context,d+k,db,n);
            } else memset(db,0,n);
            if(rop==RG_ROP_COPY) memcpy(db,sb,n);
            else for (i=0;i<n;++i) db[i]=(rg_u8)rop_apply(sb[i],db[i],rop,255UL);
        }
        if (dst->surface.pixels) memcpy(dst->surface.pixels+d+k,db,n);
        else dst->write_block(dst->vram_context,d+k,db,n);
        done+=n;
    }
}
static int blit_can_block(const RG_Device *dst,const RG_Device *src,
                          int uses_source,int uses_dest)
{
    return (dst->surface.pixels || dst->write_block) &&
           (!uses_dest || dst->surface.pixels || dst->read_block) &&
           (!uses_source || src->surface.pixels || src->read_block);
}
/* Byte-aligned raw formats share bitwise ROPs on complete byte rows.
 * Work on clipped rows, not individual pixel coordinates.
 * Offset callbacks preserve segmented/banked access;
 * no near pointer is manufactured for a callback-backed surface. */
static void blit_raw_bytes(RG_Device *dst,RG_Device *src,
                           rg_offset d,rg_offset s,rg_offset count,
                           int reverse,unsigned rop)
{
    rg_offset i;
    rg_u8 sv, dv;
    int uses_source = (rop & 3u) != (rop >> 2);
    int uses_dest = (rop & 5u) != ((rop >> 1) & 5u);
    if (d >= dst->surface.capacity || count > dst->surface.capacity - d ||
        s >= src->surface.capacity || count > src->surface.capacity - s)
        return;
    if (rop == 10u) return; /* destination identity */
    if (rop == RG_ROP_COPY && dst->surface.pixels && src->surface.pixels) {
        memmove(dst->surface.pixels + d, src->surface.pixels + s, (size_t)count);
        return;
    }
    if ((rop == RG_ROP_CLEAR || rop == RG_ROP_SET) && dst->surface.pixels) {
        memset(dst->surface.pixels + d, rop == RG_ROP_SET ? 255 : 0, (size_t)count);
        return;
    }
    if ((dst->write_block || src->read_block) &&
        blit_can_block(dst,src,uses_source,uses_dest)) {
        blit_blocks(dst,src,d,s,count,reverse,rop,uses_source,uses_dest,0u);
        return;
    }
    /* Native screen and huge DDBs both use offset callbacks. COPY does
     * not need a destination read, storage dispatch or a ROP per byte.
     * Count and offset arithmetic must remain wide even on Win16. */
    if (rop == RG_ROP_COPY && !dst->surface.pixels && !src->surface.pixels) {
        rg_offset step = reverse ? (rg_offset)-1 : 1UL;
        RG_ReadByteFn read = src->vram.read_byte;
        RG_WriteByteFn write = dst->vram.write_byte;
        void *sc = src->vram_context, *dc = dst->vram_context;
        if (reverse) { d += count - 1UL; s += count - 1UL; }
        for (i = 0; i < count; ++i) {
            sv = read(sc,s);
            write(dc,d,sv);
            s += step; d += step;
        }
        return;
    }
    for (i = 0; i < count; ++i) {
        rg_offset k = reverse ? count - 1UL - i : i;
        sv = uses_source ? (src->surface.pixels ? src->surface.pixels[s+k] :
                            src->vram.read_byte(src->vram_context,s+k)) : 0;
        dv = uses_dest ? (dst->surface.pixels ? dst->surface.pixels[d+k] :
                          dst->vram.read_byte(dst->vram_context,d+k)) : 0;
        if (rop == RG_ROP_COPY) dv = sv;
        else if (rop == RG_ROP_XOR) dv ^= sv;
        else if (rop == RG_ROP_AND) dv &= sv;
        else if (rop == RG_ROP_OR) dv |= sv;
        else dv = (rg_u8)rop_apply(sv,dv,rop,255UL);
        if (dst->surface.pixels) dst->surface.pixels[d+k] = dv;
        else dst->vram.write_byte(dst->vram_context,d+k,dv);
    }
}
static void blit_bytes_row(RG_Device *dst,RG_Device *src,
                      rg_offset drow,rg_offset srow,unsigned dx,
                      unsigned sx,unsigned n,int reverse,unsigned rop)
{
    unsigned bytes=dst->surface.pixel_ops->bits_per_pixel/8u;
    blit_raw_bytes(dst,src,drow+(rg_offset)dx*bytes,
                   srow+(rg_offset)sx*bytes,(rg_offset)n*bytes,reverse,rop);
}

/* Scalar edge/misaligned fallback for every sub-byte indexed format. */
static void blit_packed_pixels(RG_Device *dst,RG_Device *src,
                        rg_offset drow,rg_offset srow,unsigned dx,unsigned sx,
                        unsigned n,int reverse,unsigned rop)
{
    const RG_PixelOps *ops=dst->surface.pixel_ops;
    unsigned i,k;
    rg_pixel sv,dv;
    int uses_source=(rop&3u)!=(rop>>2);
    int uses_dest=(rop&5u)!=((rop>>1)&5u);
    for(i=0;i<n;++i) {
        k=reverse?n-1u-i:i;
        sv=uses_source?ops->get(src,srow,sx+k):0;
        dv=uses_dest?ops->get(dst,drow,dx+k):0;
        ops->put(dst,drow,dx+k,rop_apply(sv,dv,rop,ops->mask));
    }
}
/* Complete destination bytes use the common raw-byte kernel. A shifted
 * source uses the same bounded block snapshots, with one lookahead byte
 * per chunk. Edge pixels maintain memmove order and preserve padding. */
static void blit_packed_row(RG_Device *dst,RG_Device *src,
                      rg_offset drow,rg_offset srow,unsigned dx,
                      unsigned sx,unsigned n,int reverse,unsigned rop)
{
    unsigned per=8u/dst->surface.pixel_ops->bits_per_pixel;
    unsigned head,body,tail,shift;
    int uses_source=(rop&3u)!=(rop>>2);
    int uses_dest=(rop&5u)!=((rop>>1)&5u);
    if(rop==10u || !n) return;
    if(dx%per!=sx%per && !blit_can_block(dst,src,uses_source,uses_dest)) {
        blit_packed_pixels(dst,src,drow,srow,dx,sx,n,reverse,rop);
        return;
    }
    head=(per-dx%per)%per;
    if(head>n) head=n;
    body=(n-head)/per*per;
    tail=n-head-body;
    if(reverse) blit_packed_pixels(dst,src,drow,srow,dx+head+body,
                         sx+head+body,tail,1,rop);
    else blit_packed_pixels(dst,src,drow,srow,dx,sx,head,0,rop);
    if(body) {
        shift=((sx+head)%per)*dst->surface.pixel_ops->bits_per_pixel;
        if(shift) blit_blocks(dst,src,drow+(dx+head)/per,
                            srow+(sx+head)/per,body/per,reverse,rop,
                            uses_source,uses_dest,shift);
        else blit_raw_bytes(dst,src,drow+(dx+head)/per,
                            srow+(sx+head)/per,body/per,reverse,rop);
    }
    if(reverse) blit_packed_pixels(dst,src,drow,srow,dx,sx,head,1,rop);
    else blit_packed_pixels(dst,src,drow,srow,dx+head+body,
                            sx+head+body,tail,0,rop);
}
void rg_software_blit(RG_Device *dst, RG_Device *src, int dx, int dy,
                      int sx, int sy, int w, int h, unsigned rop)
{
    long l = 0, t = 0, r = w, b = h, q, yy, xx;
    long y0, y1, ys, x0, x1, xs;
    rg_pixel sv, dv, mask;
    int reverse_y, reverse_x;
    if (!dst || !src || w <= 0 || h <= 0 || rop > 15U ||
        dst->surface.format != src->surface.format ||
        !dst->surface.pixel_ops || !src->surface.pixel_ops) return;
    mask = dst->surface.pixel_ops->mask;
    q = -(long)dx; if (l < q) l = q;
    q = -(long)sx; if (l < q) l = q;
    q = (long)dst->surface.width - dx; if (r > q) r = q;
    q = (long)src->surface.width - sx; if (r > q) r = q;
    q = -(long)dy; if (t < q) t = q;
    q = -(long)sy; if (t < q) t = q;
    q = (long)dst->surface.height - dy; if (b > q) b = q;
    q = (long)src->surface.height - sy; if (b > q) b = q;
    if (l >= r || t >= b) return;
    reverse_y = (dst == src && dy > sy);
    reverse_x = (dst == src && dy == sy && dx > sx);
    y0 = reverse_y ? b - 1 : t; y1 = reverse_y ? t - 1 : b;
    ys = reverse_y ? -1 : 1;
    x0 = reverse_x ? r - 1 : l; x1 = reverse_x ? l - 1 : r;
    xs = reverse_x ? -1 : 1;
    if (dst->surface.pixel_ops == src->surface.pixel_ops &&
        dst->surface.pixel_ops->blit_row &&
        (dst->surface.pixels || (dst->vram.read_byte && dst->vram.write_byte)) &&
        (src->surface.pixels || (src->vram.read_byte && src->vram.write_byte))) {
        for (yy = y0; yy != y1; yy += ys) {
            rg_offset doff = (rg_offset)((long)dy + yy) * dst->surface.stride;
            rg_offset soff = (rg_offset)((long)sy + yy) * src->surface.stride;
            dst->surface.pixel_ops->blit_row(dst,src,doff,soff,
                (unsigned)((long)dx+l),(unsigned)((long)sx+l),
                (unsigned)(r-l),reverse_x,rop);
        }
        return;
    }
    for (yy = y0; yy != y1; yy += ys)
        for (xx = x0; xx != x1; xx += xs) {
            if (!rg_get_pixel(src, sx + (int)xx, sy + (int)yy, &sv)) continue;
            if (rop == RG_ROP_COPY) dv = sv;
            else {
                if (!rg_get_pixel(dst, dx + (int)xx, dy + (int)yy, &dv)) continue;
                dv = rop_apply(sv, dv, rop, mask);
            }
            rg_put_pixel(dst, dx + (int)xx, dy + (int)yy, dv);
        }
}
