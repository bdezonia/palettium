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
    if(bitmap->bmPlanes==4u) {
        if(format!=RG_FMT_INDEX4 ||
           !pal_planar_ddb_bind(&storage->planar,memory,bitmap,
                                io->cookie,io->read,io->write)) return 0;
        return memory;
    }
    if((bitmap->bmBitsPixel!=1u &&
        (format!=RG_FMT_INDEX8 || bitmap->bmBitsPixel!=8u)) ||
       !pal_ddi_bitmap_address_init(&storage->packed.map,bitmap)) return 0;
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
