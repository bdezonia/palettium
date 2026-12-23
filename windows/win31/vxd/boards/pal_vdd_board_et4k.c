/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_system.h"
#include "et4k_context.h"
#include "et4k_guest_vm.h"
#include "et4k_owner_map.h"
#include "et4k_resource_ports.h"

typedef struct Board {
    ET4K_ContextIo binding;
    ET4K_OwnerMapState owner;
    ET4K_ExtRegisters original,seed,guest;
} Board;
static Board board_state;

/* Same blanked KEY boundary qualified by the DOS context tests. Use
 * the actual guarded resident port adapter, not unrestricted OUTs.
 * Extension capture/restore independently checks indexed readback. */
static int key(void *cookie)
{
    Board *b=cookie;
    const PAL_VgaPaletteIo *p=&b->binding.base.io->ports;
    unsigned mode;
    if(!(pal_vga_index_read(p,0x3c4u,1u)&32u)) return 0;
    mode=(p->in_port(p->cookie,0x3ccu)&1u)?0x3d8u:0x3b8u;
    p->out_port(p->cookie,0x3bfu,3u);
    p->out_port(p->cookie,mode,0xa0u);
    return 1;
}
static const PAL_VgaContextIo *bind(void *cookie,const PAL_VgaPlaneIo *io,
                                  PAL_VgaOwnerMap *map)
{
    Board *b=cookie;
    if(b!=&board_state || b->binding.base.io || !io ||
       !et4k_context_init(&b->binding,io,1048576UL,b,key) ||
       !et4k_owner_map_bind(map,&b->owner,&b->binding)) return 0;
    /* This composition admits only the system VM and restores its
     * immutable entry image on exit. No guest KEY context is captured. */
    b->owner.system_only=1;
    return &b->binding.base;
}
static int prepare(void *cookie,PAL_VgaVmStorage *v)
{
    const ET4K_ContextIo *binding;
    if(!v || v->guest.memory.slot || !v->extra || v->image.extra!=v->extra) return 0;
    binding=et4k_context_from_base(v->binding);
    if(!binding || !et4k_guest_vm_bind(&v->guest,&v->slot,&v->image,binding)) return 0;
    if(pal_win31_vdd_guest_refresh(cookie,v)) return 1;
    pal_vga_guest_vm_unbind(&v->guest);
    return 0;
}
int pal_vdd_system_board_et4k(PAL_VddSystemBoard *board)
{
    if(!board || board->bind || !pal_et4k_resource_ports(&board->ports)) return 0;
    board->seed_extra=&board_state.seed; board->guest_extra=&board_state.guest;
    board->seed_copy=et4k_context_seed_text_extra; board->guest_prepare=prepare;
    board->bind=bind; board->cookie=&board_state; board->extra=&board_state.original;
    return 1;
}
