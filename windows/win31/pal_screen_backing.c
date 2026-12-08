#include <string.h>
#include "pal_screen_backing.h"

static unsigned chunk_size(rg_offset remaining)
{
    return remaining>PAL_BACKING_CHUNK?PAL_BACKING_CHUNK:(unsigned)remaining;
}
static rg_u8 *location(PAL_ScreenBacking *b,rg_offset off)
{
    return b->blocks[(unsigned)(off>>PAL_BACKING_SHIFT)].bytes+
           (unsigned)(off&(PAL_BACKING_CHUNK-1u));
}
static rg_u8 ram_read(void *ctx,rg_offset off)
{
    PAL_ScreenBacking *b=ctx;
    return off<b->length?*location(b,off):0;
}
static void ram_store(void *ctx,rg_offset off,rg_u8 value)
{
    PAL_ScreenBacking *b=ctx;
    if (off<b->length) *location(b,off)=value;
}
static void ram_write(void *ctx,rg_offset off,rg_u8 value)
{
    PAL_ScreenBacking *b=ctx;
    if (off>=b->length) return;
    ram_store(ctx,off,value);
    if (b->online) b->physical.write_byte(b->physical_context,off,value);
}
static unsigned span(rg_offset off,unsigned n)
{
    unsigned room=PAL_BACKING_CHUNK-(unsigned)(off&(PAL_BACKING_CHUNK-1u));
    return n<room?n:room;
}
static void ram_read_block(void *ctx,rg_offset off,rg_u8 *p,unsigned n)
{
    PAL_ScreenBacking *b=ctx;
    if (!n || off>b->length || n>b->length-off) return;
    while (n) {
        unsigned k=span(off,n);
        memcpy(p,location(b,off),k);
        off+=k; p+=k; n-=k;
    }
}
static void ram_store_block(void *ctx,rg_offset off,const rg_u8 *p,unsigned n)
{
    PAL_ScreenBacking *b=ctx;
    if (!n || off>b->length || n>b->length-off) return;
    while (n) {
        unsigned k=span(off,n);
        memcpy(location(b,off),p,k);
        off+=k; p+=k; n-=k;
    }
}
static void ram_write_block(void *ctx,rg_offset off,const rg_u8 *p,unsigned n)
{
    PAL_ScreenBacking *b=ctx;
    if (!n || off>b->length || n>b->length-off) return;
    ram_store_block(ctx,off,p,n);
    if (b->online) b->physical_write(b->physical_context,off,p,n);
}
static void detach(PAL_ScreenBacking *b)
{
    RG_Device *d=b->device;
    if (!b->active) return;
    d->vram=b->physical;
    d->vram_context=b->physical_context;
    d->read_block=b->physical_read;
    d->write_block=b->physical_write;
    b->active=0; b->online=0;
}
void pal_screen_backing_release(PAL_ScreenBacking *b)
{
    if (!b) return;
    /* Shutdown must never write into a display owned by another VM. */
    detach(b);
    while (b->count) b->release(&b->blocks[--b->count]);
    memset(b,0,sizeof(*b));
}
int pal_screen_backing_prepare(PAL_ScreenBacking *b,RG_Device *d,
                               PAL_BackingAlloc alloc,PAL_BackingFree release)
{
    rg_offset size,off;
    if (!b || b->device || !d || !alloc || !release ||
        d->surface.pixels || d->surface.format!=RG_FMT_INDEX8 ||
        !d->surface.stride || !d->surface.height ||
        d->surface.height>d->surface.capacity/d->surface.stride ||
        !d->vram.read_byte || !d->vram.write_byte ||
        !d->read_block || !d->write_block ||
        d->write_masked_byte || d->read_plane || d->write_plane ||
        d->ops.pixel!=rg_software_pixel || d->ops.line!=rg_software_line ||
        d->ops.fill!=rg_software_fill || d->ops.blit!=rg_software_blit)
        return 0;
    size=d->surface.stride*d->surface.height;
    if (size!=(rg_offset)d->surface.capacity ||
        size>(rg_offset)PAL_BACKING_MAX*PAL_BACKING_CHUNK) return 0;
    b->device=d; b->length=size; b->release=release;
    b->physical=d->vram; b->physical_context=d->vram_context;
    b->physical_read=d->read_block; b->physical_write=d->write_block;
    for (off=0;off<size;) {
        unsigned n=chunk_size(size-off);
        if (!alloc(&b->blocks[b->count],n)) {
            pal_screen_backing_release(b);
            return 0;
        }
        ++b->count; off+=n;
    }
    return 1;
}
int pal_screen_backing_activate(PAL_ScreenBacking *b,unsigned epoch)
{
    RG_Device *d;
    unsigned i;
    rg_offset off;
    if (!b || !b->device || b->active || b->epoch!=epoch) return 0;
    d=b->device;
    /* Seed only after the platform permits physical access. Visit high
     * chunks first, leaving the banked aperture at offset zero after
     * the final read, rather than changing the captured startup bank. */
    for (i=b->count;i;) {
        unsigned n;
        --i;
        off=(rg_offset)i*PAL_BACKING_CHUNK;
        n=chunk_size(b->length-off);
        if (b->epoch!=epoch) return 0;
        b->physical_read(b->physical_context,off,b->blocks[i].bytes,n);
    }
    if (b->epoch!=epoch) return 0;
    d->vram.read_byte=ram_read; d->vram.write_byte=ram_write;
    d->vram_context=b; d->read_block=ram_read_block; d->write_block=ram_write_block;
    b->mirror=*d;
    b->mirror.vram.write_byte=ram_store;
    b->mirror.write_block=ram_store_block;
    b->active=1; b->online=1;
    if (b->epoch!=epoch) { b->online=0; return 0; }
    return 1;
}
RG_Device *pal_screen_backing_mirror(PAL_ScreenBacking *b)
{
    return b && b->active ? &b->mirror : 0;
}
void pal_screen_backing_suspend(PAL_ScreenBacking *b)
{
    if (b) { b->online=0; ++b->epoch; }
}
int pal_screen_backing_resume(PAL_ScreenBacking *b,unsigned epoch)
{
    rg_offset off=0;
    unsigned i;
    if (!b || !b->active || b->epoch!=epoch) return 0;
    if (b->online) return 1;
    for (i=0;i<b->count;++i) {
        unsigned n=chunk_size(b->length-off);
        if (b->epoch!=epoch) return 0;
        b->physical_write(b->physical_context,off,b->blocks[i].bytes,n);
        off+=n;
    }
    if (b->epoch!=epoch) return 0;
    b->online=1;
    /* A new suspend between the test and publication still wins. */
    if (b->epoch!=epoch) { b->online=0; return 0; }
    return 1;
}
