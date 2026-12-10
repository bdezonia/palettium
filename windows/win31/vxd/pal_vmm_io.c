/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vmm_io.h"
#include <limits.h>

PAL_Win31IoResult pal_win31_io_dispatch(const RG_VideoMap *map,
                          PAL_Win31GuestLookup lookup,void *cookie,PAL_Win31IoTrap *trap)
{
    const RG_VideoVm *entry;
    RG_VideoVmRef ref;
    PAL_VgaGuestVm *guest;
    PAL_VgaGuestResult result;
    unsigned width,port;
    unsigned long value=0;

    if(!trap || !map || !lookup) return PAL_WIN31_IO_BAD_FRAME;
#if ULONG_MAX > 0xffffffffUL
    if(trap->eax>0xffffffffUL || trap->ebx>0xffffffffUL ||
       trap->ecx>0xffffffffUL || trap->edx>0xffffffffUL)
        return PAL_WIN31_IO_BAD_FRAME;
#endif
    if(trap->edx>65535UL || !trap->ebx) return PAL_WIN31_IO_BAD_FRAME;
    /* No truncation of IOType, no fallback decomposition of string,
     * repeated, word input, dword or reserved/unknown flag patterns. */
    if(trap->ecx!=PAL_WIN31_IO_BYTE_IN && trap->ecx!=PAL_WIN31_IO_BYTE_OUT &&
       trap->ecx!=PAL_WIN31_IO_WORD_OUT) return PAL_WIN31_IO_UNSUPPORTED;
    port=(unsigned)trap->edx;
    width=trap->ecx==PAL_WIN31_IO_WORD_OUT?2u:1u;
    /* Even a refused word must not wrap the port space. */
    if(width==2u && port==65535u) return PAL_WIN31_IO_UNSUPPORTED;
    if(!rg_video_map_ready(map)) return PAL_WIN31_IO_DENIED;
    entry=rg_video_vm_find(map->registry,trap->ebx);
    if(!entry) return PAL_WIN31_IO_DENIED;
    ref=entry->ref;
    if(rg_video_map_physical(map,ref)) return PAL_WIN31_IO_NEEDS_PHYSICAL;
    guest=pal_win31_guest_binding(map,lookup,cookie,ref);
    if(!guest) return PAL_WIN31_IO_DENIED;
    if(trap->ecx==PAL_WIN31_IO_BYTE_IN) {
        result=pal_vga_guest_vm_in(guest,port,width,&value);
        if(result==PAL_VGA_GUEST_OK)
            trap->eax=(trap->eax&0xffffff00UL)|(value&0xffUL);
    } else {
        /* Only AL/AX belongs to the OUT, not the upper accumulator. */
        value=trap->eax&(width==2u?0xffffUL:0xffUL);
        result=pal_vga_guest_vm_out(guest,port,width,value);
    }
    switch(result) {
    case PAL_VGA_GUEST_OK: return PAL_WIN31_IO_HANDLED;
    case PAL_VGA_GUEST_UNSUPPORTED: return PAL_WIN31_IO_UNSUPPORTED;
    case PAL_VGA_GUEST_IMAGE_FAULT: return PAL_WIN31_IO_IMAGE_FAULT;
    case PAL_VGA_GUEST_DENIED:
    default: return PAL_WIN31_IO_DENIED;
    }
}
