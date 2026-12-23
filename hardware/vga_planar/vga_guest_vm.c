/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_guest_vm.h"
#include <string.h>
#include <limits.h>

static PAL_VgaGuestMap decode(void *cookie,const PAL_VgaContextImage *s,
                              rg_offset physical,int writing,PAL_VgaCpuRoute *r)
{
    const PAL_VgaGuestVm *vm=cookie;
    if(vm->ops) return vm->ops->decode(vm,s,physical,writing,r);
    if((s->regs.seq[4]&14u)==6u) {
        if(!pal_vga_memory_sequential(&s->regs,s->store->capacity,physical,0,&r->byte))
            return PAL_VGA_GUEST_UNMAPPED;
        r->latch_address=r->byte.address;
        return PAL_VGA_GUEST_SEQUENTIAL;
    }
    return pal_vga_guest_profile_route(vm->profile,&s->regs,s->store->capacity,
                                       physical,writing,r)?
           PAL_VGA_GUEST_ROUTED:PAL_VGA_GUEST_UNMAPPED;
}
void pal_vga_guest_vm_unbind(PAL_VgaGuestVm *vm)
{
    if(vm) memset(vm,0,sizeof(*vm));
}
int pal_vga_guest_vm_bind_board(PAL_VgaGuestVm *vm,RG_VideoContext *slot,
                  PAL_VgaContextImage *image,const PAL_VgaContextIo *binding,
                  const PAL_VgaGuestProfile *profile,const PAL_VgaGuestBoardOps *ops,
                  const void *board)
{
    if(!vm) return 0;
    pal_vga_guest_vm_unbind(vm);
    if(!image || !binding || image->binding!=binding || !image->store || !profile ||
       image->store->capacity!=binding->capacity || binding->capacity!=profile->capacity ||
       (ops && (!board || !ops->check || !ops->decode || !ops->read ||
                !ops->write || !ops->indexed)) ||
       (!ops && (board || binding->capture_extra || binding->restore_extra ||
                 binding->capture_planes || binding->restore_planes ||
                 profile!=pal_vga_guest_profile(PAL_VGA_QUALIFIED_86BOX_IBM_256,binding->capacity))))
        return 0;
    if(!pal_vga_guest_memory_bind(&vm->memory,slot,image,decode,vm)) return 0;
    vm->profile=profile; vm->binding=binding; vm->ops=ops; vm->board=board;
    vm->ports.dac_commit=profile->dac_commit;
    vm->ports.status=pal_vga_timing_status; vm->ports.cookie=&vm->timing;
    return 1;
}
int pal_vga_guest_vm_bind_ibm(PAL_VgaGuestVm *vm,RG_VideoContext *slot,
                            PAL_VgaContextImage *image,const PAL_VgaContextIo *binding)
{
    return pal_vga_guest_vm_bind_board(vm,slot,image,binding,
             pal_vga_guest_profile(PAL_VGA_QUALIFIED_86BOX_IBM_256,
                                   binding?binding->capacity:0),0,0);
}
static PAL_VgaGuestResult check(PAL_VgaGuestVm *vm)
{
    PAL_VgaGuestResult rc;
    if(!vm || !vm->profile || vm->memory.cookie!=vm) return PAL_VGA_GUEST_DENIED;
    rc=pal_vga_guest_memory_check(&vm->memory);
    if(rc!=PAL_VGA_GUEST_OK) {
        pal_vga_timing_forget(&vm->timing);
        return rc;
    }
    if(vm->memory.image->binding!=vm->binding)
        return PAL_VGA_GUEST_UNSUPPORTED;
    if(vm->timing_serial!=vm->memory.slot->snapshot_serial)
        pal_vga_timing_forget(&vm->timing);
    if(vm->ops) {
        rc=vm->ops->check(&vm->memory,vm->board);
        if(rc!=PAL_VGA_GUEST_OK) pal_vga_timing_forget(&vm->timing);
    }
    return rc;
}
PAL_VgaGuestResult pal_vga_guest_vm_rebase(PAL_VgaGuestVm *vm,
                  const PAL_VgaTimingProfile *shape,rg_offset phase,unsigned num,unsigned den)
{
    PAL_VgaGuestResult rc=check(vm);
    if(rc!=PAL_VGA_GUEST_OK) return rc;
    pal_vga_timing_forget(&vm->timing);
    if(!num || !den ||
#if UINT_MAX > 65535U
       num>65535U || den>65535U ||
#endif
       !pal_vga_guest_profile_ports(vm->profile,&vm->timing,&vm->ports,
                                     &vm->memory.image->regs,shape,phase))
        return PAL_VGA_GUEST_UNSUPPORTED;
    vm->numerator=num; vm->denominator=den; vm->fraction=0;
    vm->timing_serial=vm->memory.slot->snapshot_serial;
    return PAL_VGA_GUEST_OK;
}
/* Modular multiply without a 64-bit intermediate, even on 16-bit C89.
 * Both residues below frame <= 8192*8192. At most 16 iterations. */
static rg_offset mulmod(rg_offset a,unsigned b,rg_offset frame)
{
    rg_offset result=0;
    a%=frame;
    while(b) {
        if(b&1u) result=(result+a)%frame;
        a=(a+a)%frame;
        b>>=1;
    }
    return result;
}
PAL_VgaGuestResult pal_vga_guest_vm_advance(PAL_VgaGuestVm *vm,rg_offset elapsed)
{
    PAL_VgaGuestResult rc=check(vm);
    rg_offset frame,part,whole;
    if(rc!=PAL_VGA_GUEST_OK) return rc;
    if(!vm->timing.valid) return PAL_VGA_GUEST_UNSUPPORTED;
    frame=(rg_offset)vm->timing.profile.h_total*vm->timing.profile.v_total;
    part=(elapsed%vm->denominator)*vm->numerator+vm->fraction;
    whole=mulmod(elapsed/vm->denominator,vm->numerator,frame);
    if(!pal_vga_timing_advance(&vm->timing,whole+part/vm->denominator))
        return PAL_VGA_GUEST_UNSUPPORTED;
    vm->fraction=part%vm->denominator;
    return PAL_VGA_GUEST_OK;
}
PAL_VgaGuestResult pal_vga_guest_vm_in(PAL_VgaGuestVm *vm,unsigned port,unsigned width,
                                      unsigned long *out)
{
    PAL_VgaGuestResult rc=check(vm);
    rg_u8 value;
    if(rc!=PAL_VGA_GUEST_OK) return rc;
    if(width!=1u || !out) return PAL_VGA_GUEST_UNSUPPORTED;
    rc=vm->ops?vm->ops->read(&vm->memory,vm->board,&vm->ports,port,&value):
               pal_vga_guest_port_read(&vm->memory,&vm->ports,port,&value);
    if(rc==PAL_VGA_GUEST_OK) *out=value;
    return rc;
}
static PAL_VgaGuestResult written(PAL_VgaGuestVm *vm,PAL_VgaGuestResult rc)
{
    if(rc==PAL_VGA_GUEST_OK && vm->written) vm->written(vm->written_cookie);
    return rc;
}
PAL_VgaGuestResult pal_vga_guest_vm_out(PAL_VgaGuestVm *vm,unsigned port,unsigned width,
                                       unsigned long value)
{
    PAL_VgaGuestResult rc=check(vm);
    if(rc!=PAL_VGA_GUEST_OK) return rc;
    if(width==1u && value<=255UL)
        rc=vm->ops?vm->ops->write(&vm->memory,vm->board,&vm->ports,port,(rg_u8)value):
                       pal_vga_guest_port_write(&vm->memory,&vm->ports,port,(rg_u8)value);
    else if(width==2u && value<=65535UL)
        rc=vm->ops?vm->ops->indexed(&vm->memory,vm->board,&vm->ports,port,value):
                       pal_vga_guest_port_write_indexed(&vm->memory,&vm->ports,port,value);
    else return PAL_VGA_GUEST_UNSUPPORTED;
    return written(vm,rc);
}
PAL_VgaGuestResult pal_vga_guest_vm_read(PAL_VgaGuestVm *vm,rg_offset addr,rg_u8 *out)
{
    PAL_VgaGuestResult rc=check(vm);
    return rc==PAL_VGA_GUEST_OK?pal_vga_guest_memory_read(&vm->memory,addr,out):rc;
}
PAL_VgaGuestResult pal_vga_guest_vm_write(PAL_VgaGuestVm *vm,rg_offset addr,rg_u8 value)
{
    PAL_VgaGuestResult rc=check(vm);
    if(rc!=PAL_VGA_GUEST_OK) return rc;
    return written(vm,pal_vga_guest_memory_write(&vm->memory,addr,value));
}
