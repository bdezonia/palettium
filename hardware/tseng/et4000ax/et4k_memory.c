/* SPDX-License-Identifier: Apache-2.0 */
#include "et4k_memory.h"

int et4k_memory_bank_valid(rg_offset cap,rg_u8 bank)
{
    unsigned pages;
    if(cap!=262144UL && cap!=524288UL && cap!=1048576UL) return 0;
    pages=(unsigned)(cap/PAL_VGA_MEMORY_BYTES);
    return (unsigned)(bank>>4)<pages && (unsigned)(bank&15u)<pages;
}

int et4k_memory_sequential(const PAL_VgaRegisterState *r,const ET4K_ExtRegisters *e,
                           rg_offset cap,rg_offset physical,int writing,
                           PAL_VgaMemAddress *a)
{
    if(!e || !e->valid || (e->crtc32_37[4]&0x30u) ||
       !et4k_memory_bank_valid(cap,e->bank)) return 0;
    return pal_vga_memory_sequential(r,cap,physical,writing?(e->bank&15u):(e->bank>>4),a);
}

int et4k_memory_route(const PAL_VgaRegisterState *r,const ET4K_ExtRegisters *e,
                      rg_offset cap,rg_offset physical,PAL_VgaCpuRoute *route)
{
    if(!r || !e || !e->valid || e->bank || (e->crtc32_37[4]&0x30u) ||
       (cap!=262144UL && cap!=524288UL && cap!=1048576UL)) return 0;
    return pal_vga_memory_route(r,cap,physical,(r->seq[4]&8u)?
                      PAL_VGA_LOCATION_CHAIN_PACKED:PAL_VGA_LOCATION_ODD_ALIGNED,route);
}
