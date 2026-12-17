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

int et4k_memory_packed_location(const PAL_VgaRegisterState *r,const ET4K_ExtRegisters *e,
                         rg_offset cap,rg_offset physical,int writing,PAL_VgaMemLocation *out)
{
    PAL_VgaMemLocation loc;
    unsigned bank;
    /* Conservative measured mode-2E inventory. In particular CR37
     * memory configuration and extended sequencer/attribute state
     * are not inferred from adapter capacity alone. This new route
     * is only selected by the qualified 86Box 1MiB owner adapter. */
    if(!r || !out || !e || !e->valid || cap!=1048576UL ||
       e->crtc32_37[4]!=0x43u || e->crtc32_37[5]!=0x0fu ||
       e->seq6_7[0]!=0 || e->seq6_7[1]!=0xfcu || e->attr16!=0 ||
       (r->seq[2]&15u)!=15u || (r->gc[5]&0x7bu)!=0x40u ||
       (r->gc[1]&15u) || (r->gc[3]&31u) || r->gc[8]!=255u ||
       !pal_vga_memory_location(r,cap,physical,PAL_VGA_LOCATION_CHAIN_PACKED,&loc)) return 0;
    bank=writing?e->bank&15u:e->bank>>4;
    /* v0263 native sparse cross-view: 64KiB packed segment = 16KiB
     * per canonical plane. Use the shared bank-zero location, then
     * add the selected segment's plane-row displacement. */
    loc.row+=(rg_offset)bank*(PAL_VGA_PLANE_BYTES/4UL);
    if(loc.row>=cap/4UL) return 0;
    *out=loc;
    return 1;
}

int et4k_memory_route(const PAL_VgaRegisterState *r,const ET4K_ExtRegisters *e,
                      rg_offset cap,rg_offset physical,PAL_VgaCpuRoute *route)
{
    if(!r || !e || !e->valid || e->bank || (e->crtc32_37[4]&0x30u) ||
       (cap!=262144UL && cap!=524288UL && cap!=1048576UL)) return 0;
    return pal_vga_memory_route(r,cap,physical,(r->seq[4]&8u)?
                      PAL_VGA_LOCATION_CHAIN_PACKED:PAL_VGA_LOCATION_ODD_ALIGNED,route);
}
