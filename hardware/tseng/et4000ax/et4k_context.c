/* SPDX-License-Identifier: Apache-2.0 */
#include "et4k_context.h"
#include "et4k_planes.h"

static int capture_extra(void *cookie,void *image)
{
    ET4K_ContextIo *b=cookie;
    ET4K_ExtRegisters *s=image;
    return b->ensure_key(b->key_cookie) &&
           et4k_capture_extensions(&b->base.io->ports,s,1) &&
           !(s->crtc32_37[4]&0x30u);
}
static int restore_extra(void *cookie,const void *image)
{
    ET4K_ContextIo *b=cookie;
    return b->ensure_key(b->key_cookie) &&
           et4k_restore_context_extensions(&b->base.io->ports,image,1);
}
static int capture_planes(void *cookie,const RG_VideoStore *s,rg_u8 *buf,unsigned n,
                          const PAL_VgaLatchScratch *known,PAL_VgaLatchImage *l)
{
    ET4K_ContextIo *b=cookie;
    return et4k_capture_planes(b->base.io,b->base.capacity,1,s,buf,n,known,l);
}
static int restore_planes(void *cookie,const RG_VideoStore *s,rg_u8 *buf,unsigned n,
                          rg_offset addr,const PAL_VgaLatchImage *l)
{
    ET4K_ContextIo *b=cookie;
    return et4k_restore_planes(b->base.io,b->base.capacity,1,s,buf,n,addr,l);
}
int et4k_context_init(ET4K_ContextIo *b,const PAL_VgaPlaneIo *io,rg_offset capacity,
                       void *key_cookie,int (*ensure_key)(void *))
{
    if(!b || !io || !ensure_key ||
       (capacity!=262144UL && capacity!=524288UL && capacity!=1048576UL)) return 0;
    b->base.io=io; b->base.capacity=capacity; b->base.cookie=b;
    b->base.capture_extra=capture_extra; b->base.restore_extra=restore_extra;
    b->base.capture_planes=capture_planes; b->base.restore_planes=restore_planes;
    b->key_cookie=key_cookie; b->ensure_key=ensure_key;
    return 1;
}

const ET4K_ContextIo *et4k_context_from_base(const PAL_VgaContextIo *b)
{
    if(!b || b->cookie!=(const void *)b ||
       b->capture_extra!=capture_extra || b->restore_extra!=restore_extra ||
       b->capture_planes!=capture_planes || b->restore_planes!=restore_planes)
        return 0;
    return b->cookie;
}

int et4k_context_seed_extra(const PAL_VgaContextIo *b,void *dst,const void *src)
{
    ET4K_ExtRegisters *d=dst;
    const ET4K_ExtRegisters *s=src;
    if(!b || b->capture_extra!=capture_extra || b->restore_extra!=restore_extra ||
       b->capture_planes!=capture_planes || b->restore_planes!=restore_planes ||
       !d || !s || d==s || !s->valid || (s->crtc32_37[4]&0x30u)) return 0;
    *d=*s;
    return 1;
}

int et4k_context_seed_text_extra(const PAL_VgaContextIo *b,void *dst,const void *src)
{
    const ET4K_ExtRegisters *s=src;
    return s && !s->bank && et4k_context_seed_extra(b,dst,src);
}
