/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vmm_alloc.h"
#include <limits.h>

#if UINT_MAX < 0xffffffffUL
#error Win386 page backing requires a flat 32-bit or wider compiler
#endif

#define PAGE_BYTES 4096UL
#define MAX_BYTES 0xfffff000UL
static int range(const PAL_Win31PageBlock *b,rg_offset off,unsigned n)
{
    if(!b || !b->lease || !b->handle || !b->linear || !n ||
       off>b->capacity || (rg_offset)n>b->capacity-off) return 0;
#if UINT_MAX > 65535UL
    if(n>65535UL) return 0;
#endif
    return 1;
}
static int read_store(void *cookie,rg_offset off,rg_u8 *dst,unsigned n)
{
    PAL_Win31PageBlock *b=cookie;
    const rg_u8 *src;
    if(!dst || !range(b,off,n)) return 0;
    src=b->linear+off;
    while(n--) *dst++=*src++;
    return 1;
}
static int write_store(void *cookie,rg_offset off,const rg_u8 *src,unsigned n)
{
    PAL_Win31PageBlock *b=cookie;
    rg_u8 *dst;
    if(!src || !range(b,off,n)) return 0;
    dst=b->linear+off;
    while(n--) *dst++=*src++;
    return 1;
}
static int acquire(void *cookie,rg_offset capacity,RG_VideoStore *out)
{
    PAL_Win31PageBlock *b=cookie;
    rg_u8 *linear=0;
    unsigned long handle;
    if(!b || !out || b->lease || b->handle || !capacity ||
       capacity>MAX_BYTES || capacity%PAGE_BYTES) return 0;
    handle=b->services.allocate(b->services.cookie,capacity/PAGE_BYTES,&linear);
    if(!handle) return 0;
    b->handle=handle; b->linear=linear; b->lease=out;
    b->capacity=linear?capacity:0;
#if ULONG_MAX > 0xffffffffUL
    if(handle>0xffffffffUL) b->capacity=0;
#endif
    out->cookie=b; out->capacity=b->capacity;
    out->read=read_store; out->write=write_store;
    /* Even malformed output owns a handle; caller must retire it. */
    return 1;
}
static int release(void *cookie,RG_VideoStore *store)
{
    PAL_Win31PageBlock *b=cookie;
    if(!b || !b->handle || b->lease!=store ||
       !b->services.release(b->services.cookie,b->handle)) return 0;
    b->handle=0; b->linear=0; b->lease=0; b->capacity=0;
    store->cookie=0; store->capacity=0; store->read=0; store->write=0;
    return 1;
}
int pal_win31_page_allocator(PAL_Win31PageBlock *b,const PAL_Win31PageServices *s,
                            RG_VideoStoreAllocator *out)
{
    if(!b || b->lease || b->handle || !s || !s->allocate || !s->release || !out)
        return 0;
    b->services=*s;
    out->cookie=b; out->acquire=acquire; out->release=release;
    return 1;
}
