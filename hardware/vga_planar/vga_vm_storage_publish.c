/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_vm_storage_internal.h"

PAL_VgaVmStorageResult pal_vga_vm_storage_publish(PAL_VgaVmStorage *s,RG_VideoVmRef ref)
{
    const PAL_VgaContextImage *i;
    if(!pal_vga_storage_matches(s,ref) || s->entry.state!=RG_VM_CREATING || s->slot.saved)
        return PAL_VGA_VM_STORAGE_INVALID;
    i=&s->image;
    if(!pal_vga_storage_binding_valid(s->binding,s->extra) || i->binding!=s->binding ||
       i->store!=&s->store || i->extra!=s->extra ||
       s->store.capacity!=s->binding->capacity || !s->store.read || !s->store.write ||
       !i->valid || !i->regs.valid || !i->latches.valid ||
       !pal_vga_access_ready(&i->access) || i->access.attr_index!=i->regs.attr_index ||
       i->access.color_io!=(i->regs.misc&1u) ||
       i->scratch_address>=s->store.capacity/4UL)
        return PAL_VGA_VM_STORAGE_NOT_READY;
    if(rg_video_vm_publish(s->registry,ref,1)!=RG_VIDEO_OK)
        return PAL_VGA_VM_STORAGE_REGISTRY_REFUSED;
    return PAL_VGA_VM_STORAGE_OK;
}
