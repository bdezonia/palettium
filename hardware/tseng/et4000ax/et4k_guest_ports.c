/* SPDX-License-Identifier: Apache-2.0 */
#include "et4k_guest_ports.h"
#include "et4k_memory.h"

#define BANK_PORT 0x3cdu

PAL_VgaGuestResult et4k_guest_check(PAL_VgaGuestMemory *g,const ET4K_ContextIo *b)
{
    PAL_VgaGuestResult rc=pal_vga_guest_memory_check(g);
    const ET4K_ExtRegisters *e;
    if(rc!=PAL_VGA_GUEST_OK) return rc;
    /* Wrong adapter is a refused request, not evidence of image damage.
     * Do not cast another board's opaque extra or use its capacity. */
    if(!b || g->image->binding!=&b->base) return PAL_VGA_GUEST_UNSUPPORTED;
    e=g->image->extra;
    if(!e || !e->valid || (e->crtc32_37[4]&0x30u))
        return pal_vga_guest_memory_fault(g);
    if(b->base.capacity!=262144UL && b->base.capacity!=524288UL &&
       b->base.capacity!=1048576UL) return pal_vga_guest_memory_fault(g);
    return PAL_VGA_GUEST_OK;
}
PAL_VgaGuestResult et4k_guest_port_read(PAL_VgaGuestMemory *g,const ET4K_ContextIo *b,
                                        const PAL_VgaPortModel *model,unsigned port,rg_u8 *out)
{
    PAL_VgaGuestResult rc=et4k_guest_check(g,b);
    const ET4K_ExtRegisters *e;
    if(rc!=PAL_VGA_GUEST_OK) return rc;
    if(port!=BANK_PORT) return pal_vga_guest_port_read(g,model,port,out);
    if(!out) return PAL_VGA_GUEST_UNSUPPORTED;
    e=g->image->extra;
    *out=e->bank;
    return PAL_VGA_GUEST_OK;
}
PAL_VgaGuestResult et4k_guest_port_write(PAL_VgaGuestMemory *g,const ET4K_ContextIo *b,
                                         const PAL_VgaPortModel *model,unsigned port,rg_u8 value)
{
    PAL_VgaGuestResult rc=et4k_guest_check(g,b);
    ET4K_ExtRegisters *e;
    if(rc!=PAL_VGA_GUEST_OK) return rc;
    if(port!=BANK_PORT) return pal_vga_guest_port_write(g,model,port,value);
    /* Restrict new selections to the installed sequential plane pages.
     * Packed bank scaling and alias/out-of-range behavior are not
     * inferred here. Preserve the raw captured byte on refusal. */
    if(!et4k_memory_bank_valid(b->base.capacity,value))
        return PAL_VGA_GUEST_UNSUPPORTED;
    e=g->image->extra;
    e->bank=value;
    return PAL_VGA_GUEST_OK;
}
PAL_VgaGuestResult et4k_guest_port_write_indexed(PAL_VgaGuestMemory *g,const ET4K_ContextIo *b,
                                      const PAL_VgaPortModel *model,unsigned port,unsigned long word)
{
    PAL_VgaGuestResult rc=et4k_guest_check(g,b);
    if(rc!=PAL_VGA_GUEST_OK) return rc;
    return pal_vga_guest_port_write_indexed(g,model,port,word);
}
