/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_system.h"

static PAL_VgaContextIo binding;
static const PAL_VgaContextIo *bind(void *cookie,const PAL_VgaPlaneIo *io,
                                  PAL_VgaOwnerMap *map)
{
    PAL_VgaContextIo *b=cookie;
    if(b!=&binding || b->io || !io) return 0;
    b->io=io; b->capacity=PAL_VGA_MEMORY_BYTES;
    return pal_vga_owner_map_bind_ibm(map,b)?b:0;
}
static int prepare(void *cookie,PAL_VgaVmStorage *v)
{
    if(!v || v->guest.memory.slot || v->extra || v->image.extra ||
       !pal_vga_guest_vm_bind_ibm(&v->guest,&v->slot,&v->image,v->binding)) return 0;
    if(pal_win31_vdd_guest_refresh(cookie,v)) return 1;
    pal_vga_guest_vm_unbind(&v->guest);
    return 0;
}
int pal_vdd_system_board_vga(PAL_VddSystemBoard *board)
{
    if(!board || board->bind || !pal_vga_resource_ports_base(&board->ports)) return 0;
    board->seed_extra=board->guest_extra=0;
    board->seed_copy=0; board->guest_prepare=prepare;
    board->bind=bind; board->cookie=&binding; board->extra=0;
    return 1;
}
