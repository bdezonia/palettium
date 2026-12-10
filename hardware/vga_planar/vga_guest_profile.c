/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_guest_profile.h"

static const PAL_VgaGuestProfile ibm_86box={
    262144UL,PAL_VGA_DAC_TRIPLET,PAL_VGA_STATUS7_ZERO,
    PAL_VGA_LOCATION_CHAIN_ALIGNED,1
};
static const PAL_VgaGuestProfile et4k_86box={
    1048576UL,PAL_VGA_DAC_TRIPLET,PAL_VGA_STATUS7_INVERSE_VR,
    PAL_VGA_LOCATION_CHAIN_PACKED,1
};
const PAL_VgaGuestProfile *pal_vga_guest_profile(PAL_VgaQualifiedBoard board,rg_offset capacity)
{
    const PAL_VgaGuestProfile *p=0;
    if(board==PAL_VGA_QUALIFIED_86BOX_IBM_256) p=&ibm_86box;
    else if(board==PAL_VGA_QUALIFIED_86BOX_ET4K_1024) p=&et4k_86box;
    return p && p->capacity==capacity?p:0;
}
int pal_vga_guest_profile_ports(const PAL_VgaGuestProfile *p,PAL_VgaTiming *t,
                 PAL_VgaPortModel *model,const PAL_VgaRegisterState *r,
                 const PAL_VgaTimingProfile *shape,rg_offset phase)
{
    if(!p || !model ||
       (p->dac_commit!=PAL_VGA_DAC_COMPONENT && p->dac_commit!=PAL_VGA_DAC_TRIPLET)) {
        pal_vga_timing_forget(t);
        return 0;
    }
    if(!pal_vga_timing_init(t,r,shape,phase,p->status7)) return 0;
    model->dac_commit=p->dac_commit;
    model->status=pal_vga_timing_status;
    model->cookie=t;
    return 1;
}
int pal_vga_guest_profile_route(const PAL_VgaGuestProfile *p,
                const PAL_VgaRegisterState *r,rg_offset capacity,
                rg_offset physical,int writing,PAL_VgaCpuRoute *route)
{
    PAL_VgaCpuRoute next;
    PAL_VgaLocationLayout layout;
    if(!p || !r || !route || capacity!=p->capacity ||
       (p->chain_layout!=PAL_VGA_LOCATION_CHAIN_ALIGNED &&
        p->chain_layout!=PAL_VGA_LOCATION_CHAIN_PACKED) ||
       (writing && p->routed_replace!=1u) ||
       (!writing && (r->gc[5]&8u))) return 0;
    layout=(r->seq[4]&8u)?p->chain_layout:PAL_VGA_LOCATION_ODD_ALIGNED;
    if(!pal_vga_memory_route(r,capacity,physical,layout,&next) ||
       (writing && !pal_vga_route_write_ready(r,&next))) return 0;
    *route=next;
    return 1;
}
