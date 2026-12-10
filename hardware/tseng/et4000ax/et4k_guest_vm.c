/* SPDX-License-Identifier: Apache-2.0 */
#include "et4k_guest_vm.h"
#include "et4k_memory.h"

static PAL_VgaGuestResult check(PAL_VgaGuestMemory *g,const void *b)
{
    return et4k_guest_check(g,b);
}
static PAL_VgaGuestMap decode(const PAL_VgaGuestVm *vm,const PAL_VgaContextImage *s,
                              rg_offset physical,int writing,PAL_VgaCpuRoute *r)
{
    const ET4K_ExtRegisters *ext=s->extra;
    rg_offset cap=s->store->capacity;
    if((s->regs.seq[4]&14u)==6u) {
        if(!et4k_memory_sequential(&s->regs,ext,cap,physical,writing,&r->byte))
            return PAL_VGA_GUEST_UNMAPPED;
        r->latch_address=r->byte.address;
        return PAL_VGA_GUEST_SEQUENTIAL;
    }
    if(!ext || !ext->valid || ext->bank || (ext->crtc32_37[4]&0x30u))
        return PAL_VGA_GUEST_UNMAPPED;
    return pal_vga_guest_profile_route(vm->profile,&s->regs,cap,physical,writing,r)?
        PAL_VGA_GUEST_ROUTED:PAL_VGA_GUEST_UNMAPPED;
}
static PAL_VgaGuestResult read(PAL_VgaGuestMemory *g,const void *b,
                               const PAL_VgaPortModel *m,unsigned p,rg_u8 *out)
{
    return et4k_guest_port_read(g,b,m,p,out);
}
static PAL_VgaGuestResult write(PAL_VgaGuestMemory *g,const void *b,
                                const PAL_VgaPortModel *m,unsigned p,rg_u8 value)
{
    return et4k_guest_port_write(g,b,m,p,value);
}
static PAL_VgaGuestResult indexed(PAL_VgaGuestMemory *g,const void *b,
                                  const PAL_VgaPortModel *m,unsigned p,unsigned long value)
{
    return et4k_guest_port_write_indexed(g,b,m,p,value);
}
static const PAL_VgaGuestBoardOps ops={check,decode,read,write,indexed};
int et4k_guest_vm_bind(PAL_VgaGuestVm *vm,RG_VideoContext *slot,
                       PAL_VgaContextImage *image,const ET4K_ContextIo *b)
{
    return pal_vga_guest_vm_bind_board(vm,slot,image,b?&b->base:0,
             pal_vga_guest_profile(PAL_VGA_QUALIFIED_86BOX_ET4K_1024,b?b->base.capacity:0),
             &ops,b);
}
