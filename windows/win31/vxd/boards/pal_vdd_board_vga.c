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
int pal_vdd_system_board_vga(PAL_VddSystemBoard *board)
{
    if(!board || board->bind || !pal_vga_resource_ports_base(&board->ports)) return 0;
    board->bind=bind; board->cookie=&binding; board->extra=0;
    return 1;
}
