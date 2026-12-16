/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_vm_storage_internal.h"
#include <limits.h>

int pal_vga_storage_seed_eligible(const PAL_VgaVmStorage *s,RG_VideoVmRef ref)
{
    const RG_VideoOwner *o;
    if(!pal_vga_storage_matches(s,ref) || s->entry.state!=RG_VM_CREATING ||
       s->slot.saved || s->guest.memory.slot || s->image.valid ||
       !pal_vga_storage_binding_valid(s->binding,s->extra) ||
       s->image.binding!=s->binding || s->image.store!=&s->store ||
       s->image.extra!=s->extra || s->store.capacity!=s->binding->capacity ||
       !s->store.read || !s->store.write) return 0;
    o=s->slot.owner;
    return o && o==s->registry->owner && o->current!=&s->slot &&
           (o->phase==RG_VIDEO_IDLE || o->phase==RG_VIDEO_OWNED);
}

/* Same offsets, never a 16-bit capacity/offset. Using separate passes
 * also catches writes which clobber earlier chunks via aliased pages. */
static int copy_store(const RG_VideoStore *d,const RG_VideoStore *s,
                      rg_u8 *buf,unsigned n)
{
    rg_offset pos,left;
    unsigned chunk,k,half=n/2u;
    for(pos=0;pos<s->capacity;pos+=chunk) {
        left=s->capacity-pos; chunk=left<n?(unsigned)left:n;
        if(!s->read(s->cookie,pos,buf,chunk) ||
           !d->write(d->cookie,pos,buf,chunk)) return 0;
    }
    for(pos=0;pos<s->capacity;pos+=chunk) {
        left=s->capacity-pos; chunk=left<half?(unsigned)left:half;
        if(!s->read(s->cookie,pos,buf,chunk) ||
           !d->read(d->cookie,pos,buf+half,chunk)) return 0;
        for(k=0;k<chunk;++k) if(buf[k]!=buf[half+k]) return 0;
    }
    return 1;
}

static PAL_VgaVmStorageResult seed(PAL_VgaVmStorage *d,
    const PAL_VgaContextImage *s,PAL_VgaSeedExtra extra,rg_u8 *buf,unsigned n)
{
    if(!s || !buf || n<2u ||
#if UINT_MAX > 65535UL
       n>65535u ||
#endif
       s==&d->image || s->binding!=d->binding ||
       !pal_vga_storage_image_ready(s) || s->store==&d->store ||
       (s->store->cookie==d->store.cookie && s->store->read==d->store.read) ||
       (d->extra && (s->extra==d->extra || !extra)) ||
       (!d->extra && extra))
        return PAL_VGA_VM_STORAGE_INVALID;

    /* Do not expose a successfully copied prefix as a complete image.
     * Allocator/extension callback must never alias the source. */
    d->image.regs.valid=0;
    d->image.latches.valid=0;
    pal_vga_access_invalidate(&d->image.access);
    if(!copy_store(&d->store,s->store,buf,n) ||
       (extra && !extra(d->binding,d->extra,s->extra)))
        return PAL_VGA_VM_STORAGE_COPY_FAILED;
    d->image.regs=s->regs;
    d->image.access=s->access;
    d->image.latches=s->latches;
    d->image.scratch_address=s->scratch_address;
    d->image.valid=1;
    return PAL_VGA_VM_STORAGE_OK;
}

PAL_VgaVmStorageResult pal_vga_vm_storage_seed_from_template(
    PAL_VgaVmStorage *d,RG_VideoVmRef ref,const PAL_VgaContextImage *s,
    PAL_VgaSeedExtra extra,rg_u8 *buf,unsigned n)
{
    const RG_VideoVm *p;
    if(!pal_vga_storage_seed_eligible(d,ref)) return PAL_VGA_VM_STORAGE_INVALID;
    for(p=d->registry->head;p;p=p->next)
        if(p->slot->storage==s) return PAL_VGA_VM_STORAGE_INVALID;
    return seed(d,s,extra,buf,n);
}
PAL_VgaVmStorageResult pal_vga_vm_storage_seed_from_vm(
    PAL_VgaVmStorage *d,RG_VideoVmRef ref,const PAL_VgaVmStorage *s,
    RG_VideoVmRef source,PAL_VgaSeedExtra extra,rg_u8 *buf,unsigned n)
{
    if(!pal_vga_storage_seed_eligible(d,ref) || !pal_vga_storage_matches(s,source) ||
       s->registry!=d->registry || s==d ||
       (s->entry.state!=RG_VM_RUNNABLE && s->entry.state!=RG_VM_SUSPENDED) ||
       !rg_video_can_virtual(&s->slot) || s->image.store!=&s->store ||
       s->image.binding!=s->binding || s->image.extra!=s->extra)
        return PAL_VGA_VM_STORAGE_INVALID;
    return seed(d,&s->image,extra,buf,n);
}
