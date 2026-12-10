/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_guest_memory.h"
#include <string.h>

int pal_vga_guest_memory_bind(PAL_VgaGuestMemory *g,RG_VideoContext *slot,
                             PAL_VgaContextImage *image,PAL_VgaGuestDecode decode,void *cookie)
{
    if(!g) return 0;
    memset(g,0,sizeof(*g));
    if(!slot || !slot->owner || !slot->storage || !image || !decode) return 0;
    g->slot=slot; g->owner=slot->owner; g->storage_identity=slot->storage;
    g->image=image; g->decode=decode; g->cookie=cookie;
    return 1;
}
PAL_VgaGuestResult pal_vga_guest_memory_fault(PAL_VgaGuestMemory *g)
{
    /* Same serialized interval as the failed private I/O. No physical
     * owner change or retry; a partially modified private image must
     * not retain manager permission. */
    g->image->valid=0; g->image->latches.valid=0;
    (void)rg_video_set_saved(g->slot,0);
    return PAL_VGA_GUEST_IMAGE_FAULT;
}
PAL_VgaGuestResult pal_vga_guest_memory_check(PAL_VgaGuestMemory *g)
{
    if(!g || !g->slot || !g->image || !g->decode ||
       g->slot->owner!=g->owner || g->slot->storage!=g->storage_identity ||
       !rg_video_can_virtual(g->slot)) return PAL_VGA_GUEST_DENIED;
    if(!g->image->valid || !g->image->latches.valid || !g->image->regs.valid ||
       !pal_vga_access_ready(&g->image->access) ||
       (g->image->regs.misc&1u)!=g->image->access.color_io ||
       g->image->regs.attr_index!=g->image->access.attr_index ||
       !g->image->binding || !g->image->store ||
       g->image->store->capacity!=g->image->binding->capacity ||
       !g->image->store->read || !g->image->store->write) return pal_vga_guest_memory_fault(g);
    return PAL_VGA_GUEST_OK;
}
static PAL_VgaGuestResult access_byte(PAL_VgaGuestMemory *g,rg_offset physical,
                                      int writing,rg_u8 *value)
{
    PAL_VgaCpuRoute route;
    PAL_VgaGuestMap map;
    PAL_VgaGuestResult rc=pal_vga_guest_memory_check(g);
    int ok;
    if(rc!=PAL_VGA_GUEST_OK) return rc;
    if(!value) return PAL_VGA_GUEST_UNSUPPORTED;
    memset(&route,0,sizeof(route));
    map=g->decode(g->cookie,g->image,physical,writing,&route);
    if(map==PAL_VGA_GUEST_SEQUENTIAL && route.byte.address==route.latch_address)
        ok=writing?pal_vga_virtual_write(g->image,&route.byte,*value):
                   pal_vga_virtual_read(g->image,&route.byte,value);
    else if(map==PAL_VGA_GUEST_ROUTED)
        ok=writing?pal_vga_virtual_routed_write(g->image,&route,*value):
                   pal_vga_virtual_routed_read(g->image,&route,value);
    else return PAL_VGA_GUEST_UNSUPPORTED;
    rc=pal_vga_guest_memory_check(g);
    if(rc!=PAL_VGA_GUEST_OK) return rc;
    return ok?PAL_VGA_GUEST_OK:PAL_VGA_GUEST_UNSUPPORTED;
}
PAL_VgaGuestResult pal_vga_guest_memory_read(PAL_VgaGuestMemory *g,rg_offset physical,rg_u8 *value)
{
    return access_byte(g,physical,0,value);
}
PAL_VgaGuestResult pal_vga_guest_memory_write(PAL_VgaGuestMemory *g,rg_offset physical,rg_u8 value)
{
    return access_byte(g,physical,1,&value);
}
