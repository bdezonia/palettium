/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_vm_storage_internal.h"

/* Standalone resident lifetime code must not require a C runtime. */
static void clear_storage(PAL_VgaVmStorage *s)
{
    unsigned char *p=(unsigned char *)s;
    unsigned n=sizeof(*s);
    while(n--) *p++=0;
}

int pal_vga_storage_binding_valid(const PAL_VgaContextIo *b,void *extra)
{
    if(!b || !b->io || !b->io->ports.in_port || !b->io->ports.out_port ||
       !b->io->read || !b->io->write || !b->capacity ||
       b->capacity%PAL_VGA_MEMORY_BYTES ||
       b->capacity>16UL*PAL_VGA_MEMORY_BYTES) return 0;
    if(b->capture_extra || b->restore_extra || b->capture_planes || b->restore_planes)
        return b->capture_extra && b->restore_extra && b->capture_planes &&
               b->restore_planes && extra;
    return b->capacity==PAL_VGA_MEMORY_BYTES && !extra;
}
PAL_VgaVmStorageResult pal_vga_vm_storage_retry(PAL_VgaVmStorage *s)
{
    if(!s || s->phase!=PAL_VGA_VM_STORAGE_PENDING || s->slot.owner ||
       s->entry.state!=RG_VM_EMPTY || !s->allocator.release)
        return PAL_VGA_VM_STORAGE_INVALID;
    if(!s->allocator.release(s->allocator.cookie,&s->store))
        return PAL_VGA_VM_STORAGE_RELEASE_PENDING;
    clear_storage(s);
    return PAL_VGA_VM_STORAGE_OK;
}
PAL_VgaVmStorageResult pal_vga_vm_storage_create(PAL_VgaVmStorage *s,
    RG_VideoVmRegistry *r,const PAL_VgaContextIo *b,void *extra,
    const RG_VideoStoreAllocator *a,unsigned long handle,int system)
{
    PAL_VgaVmStorageResult rc;
    if(!s || s->phase!=PAL_VGA_VM_STORAGE_EMPTY || s->slot.owner ||
       s->entry.state!=RG_VM_EMPTY || !r || !a || !a->acquire || !a->release ||
       !pal_vga_storage_binding_valid(b,extra)) return PAL_VGA_VM_STORAGE_INVALID;
    s->allocator=*a;
    if(!s->allocator.acquire(s->allocator.cookie,b->capacity,&s->store)) {
        clear_storage(s);
        return PAL_VGA_VM_STORAGE_ALLOC_FAILED;
    }
    s->phase=PAL_VGA_VM_STORAGE_PENDING;
    if(s->store.capacity!=b->capacity || !s->store.read || !s->store.write) {
        rc=pal_vga_vm_storage_retry(s);
        return rc==PAL_VGA_VM_STORAGE_OK?PAL_VGA_VM_STORAGE_ALLOC_FAILED:rc;
    }
    s->binding=b; s->extra=extra;
    s->image.binding=b; s->image.store=&s->store; s->image.extra=extra;
    if(rg_video_vm_create(r,&s->entry,&s->slot,&s->image,handle,system)!=RG_VIDEO_OK) {
        rc=pal_vga_vm_storage_retry(s);
        return rc==PAL_VGA_VM_STORAGE_OK?PAL_VGA_VM_STORAGE_REGISTRY_REFUSED:rc;
    }
    s->registry=r; s->phase=PAL_VGA_VM_STORAGE_ATTACHED;
    return PAL_VGA_VM_STORAGE_OK;
}
int pal_vga_storage_matches(const PAL_VgaVmStorage *s,RG_VideoVmRef ref)
{
    return s && s->phase==PAL_VGA_VM_STORAGE_ATTACHED &&
           rg_video_vm_resolve(s->registry,ref)==&s->entry &&
           s->entry.slot==&s->slot && s->slot.storage==&s->image;
}
PAL_VgaVmStorageResult pal_vga_vm_storage_destroy(PAL_VgaVmStorage *s,RG_VideoVmRef ref)
{
    if(!pal_vga_storage_matches(s,ref) || s->guest.memory.slot)
        return PAL_VGA_VM_STORAGE_INVALID;
    if(rg_video_vm_destroy(s->registry,ref)!=RG_VIDEO_OK)
        return PAL_VGA_VM_STORAGE_REGISTRY_REFUSED;
    s->image.valid=0;
    s->registry=0; s->phase=PAL_VGA_VM_STORAGE_PENDING;
    return pal_vga_vm_storage_retry(s);
}
