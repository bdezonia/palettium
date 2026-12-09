/* SPDX-License-Identifier: Apache-2.0 */
#include "et4k_memory.h"

int et4k_memory_sequential(const PAL_VgaRegisterState *r,const ET4K_ExtRegisters *e,
                           rg_offset cap,rg_offset physical,int writing,
                           PAL_VgaMemAddress *a)
{
    unsigned pages,read,write;
    if(!e || !e->valid || (e->crtc32_37[4]&0x30u) ||
       (cap!=262144UL && cap!=524288UL && cap!=1048576UL)) return 0;
    pages=(unsigned)(cap/PAL_VGA_MEMORY_BYTES);
    read=e->bank>>4; write=e->bank&15u;
    if(read>=pages || write>=pages) return 0;
    return pal_vga_memory_sequential(r,cap,physical,writing?write:read,a);
}
