#include "pal_ddi_bind.h"

static rg_u8 packed_read(void *ctx,rg_offset pos)
{
    PAL_DDIBitmapStorage *b=(PAL_DDIBitmapStorage *)ctx;
    PAL_U16 sel,off;
    if(!pal_ddi_bitmap_address(&b->packed.map,pos,&sel,&off)) return 0;
    return b->packed.io->read(b->packed.io->cookie,sel,off);
}

static void packed_write(void *ctx,rg_offset pos,rg_u8 value)
{
    PAL_DDIBitmapStorage *b=(PAL_DDIBitmapStorage *)ctx;
    PAL_U16 sel,off;
    if(pal_ddi_bitmap_address(&b->packed.map,pos,&sel,&off))
        b->packed.io->write(b->packed.io->cookie,sel,off,value);
}

RG_PixelFormat pal_ddi_memory_format(RG_PixelFormat display,
                                     unsigned planes,unsigned bpp)
{
    if(display!=RG_FMT_INDEX4 && display!=RG_FMT_INDEX8) return 0;
    if(planes==1u && bpp==1u) return RG_FMT_INDEX1;
    if(display==RG_FMT_INDEX4 && planes==4u && bpp==1u) return display;
    if(display==RG_FMT_INDEX8 && planes==1u && bpp==8u) return display;
    return 0;
}

RG_Device *pal_ddi_bind_target(RG_Device *screen, PAL_U32 screen_token,
    PAL_U32 token, const PAL_BITMAP16 *bitmap, RG_Device *memory,
    PAL_DDIBitmapStorage *storage, const PAL_DDIMemory *io,
    const PAL_DDIPackedOps *fast)
{
    RG_VramOps ops;
    void *context;
    RG_PixelFormat format;
    if(!screen || !screen_token || !token) return 0;
    format=screen->surface.format;
    if(format!=RG_FMT_INDEX4 && format!=RG_FMT_INDEX8) return 0;
    if(!bitmap) return token==screen_token?screen:0;
    if(token==screen_token || !memory || !storage ||
       !io || !io->read || !io->write) return 0;
    format=pal_ddi_memory_format(format,bitmap->bmPlanes,bitmap->bmBitsPixel);
    if(!format) return 0;
    if(format==RG_FMT_INDEX4) {
        if(!pal_planar_ddb_bind(&storage->planar,memory,bitmap,
                                io->cookie,io->read,io->write)) return 0;
        return memory;
    }
    if(!pal_ddi_bitmap_address_init(&storage->packed.map,bitmap)) return 0;
    if(fast) {
        if(storage->packed.map.segment_bytes) ops=fast->huge_ops;
        else ops=fast->small_ops;
        context=&storage->packed.map;
    } else {
        storage->packed.io=io;
        ops.read_byte=packed_read; ops.write_byte=packed_write;
        context=storage;
    }
    if(!pal_ddi_bitmap_device(memory,bitmap,ops,context)) return 0;
    if(fast) {
        memory->read_block=fast->read_block;
        memory->write_block=fast->write_block;
    }
    return memory;
}

/* Describe the actual storage rather than the logical renderer stride:
 * the planar provider presents a packed INDEX4 stream over plane rows. */
typedef struct PAL_DDIStorageView {
    PAL_U32 base, bytes, row_bytes, segment_bytes;
    PAL_U16 increment;
} PAL_DDIStorageView;

static void storage_view(PAL_DDIStorageView *v,const RG_Device *d,
                         const PAL_DDIBitmapStorage *b)
{
    if(d->surface.format==RG_FMT_INDEX4) {
        v->base=b->planar.base;
        v->bytes=4UL*b->planar.plane_bytes;
        v->row_bytes=4UL*b->planar.pitch;
        v->segment_bytes=v->row_bytes*b->planar.scans;
        v->increment=b->planar.increment;
    } else {
        v->base=b->packed.map.address;
        v->bytes=b->packed.map.capacity;
        v->row_bytes=d->surface.stride;
        v->segment_bytes=b->packed.map.segment_bytes;
        v->increment=b->packed.map.increment;
    }
}

static PAL_U32 last_selector(const PAL_DDIStorageView *v)
{
    PAL_U32 sel=v->base>>16;
    if(v->segment_bytes)
        sel+=((v->bytes-1UL)/v->segment_bytes)*v->increment;
    return sel;
}

RG_Device *pal_ddi_alias_source(RG_Device *dest,
    const PAL_DDIBitmapStorage *dst, RG_Device *source,
    const PAL_DDIBitmapStorage *src, int same_token)
{
    PAL_DDIStorageView a,b;
    PAL_U32 ao,bo;
    if(!dest || !source) return 0;
    if(dest==source) return dest;
    if(!dst || !src) return same_token?0:source;
    storage_view(&a,dest,dst);
    storage_view(&b,source,src);
    if(a.base==b.base && a.bytes==b.bytes &&
       a.row_bytes==b.row_bytes && a.segment_bytes==b.segment_bytes &&
       a.increment==b.increment &&
       dest->surface.format==source->surface.format &&
       dest->surface.width==source->surface.width &&
       dest->surface.height==source->surface.height) return dest;
    if(same_token) return 0;
    /* Huge selector ranges are deliberately conservative. Small spans
     * in one selector can be independent if their byte ranges are disjoint. */
    if(last_selector(&a)<(b.base>>16) ||
       last_selector(&b)<(a.base>>16)) return source;
    if(a.increment || b.increment) return 0;
    ao=a.base&65535UL; bo=b.base&65535UL;
    if(ao<bo+b.bytes && bo<ao+a.bytes) return 0;
    return source;
}
