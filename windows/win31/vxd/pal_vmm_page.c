/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vmm_page.h"
#include <limits.h>

PAL_Win31PageResult pal_win31_page_fault(const RG_VideoMap *map,
                                       unsigned long handle,unsigned long page)
{
    const RG_VideoVm *entry;
    if(!map || !handle || page>0xffUL) return PAL_WIN31_PAGE_BAD_FRAME;
#if ULONG_MAX > 0xffffffffUL
    if(handle>0xffffffffUL) return PAL_WIN31_PAGE_BAD_FRAME;
#endif
    if(page<0xa0UL || page>0xbfUL) return PAL_WIN31_PAGE_OUTSIDE;
    if(!rg_video_map_ready(map)) return PAL_WIN31_PAGE_DENIED;
    entry=rg_video_vm_find(map->registry,handle);
    if(!entry) return PAL_WIN31_PAGE_DENIED;
    if(rg_video_map_physical(map,entry->ref)) return PAL_WIN31_PAGE_NEEDS_PHYSICAL;
    if(rg_video_map_guest(map,entry->ref)) return PAL_WIN31_PAGE_NEEDS_DECODE;
    return PAL_WIN31_PAGE_DENIED;
}
PAL_Win31PageResult pal_win31_page_byte(const RG_VideoMap *map,
                  PAL_Win31GuestLookup lookup,void *cookie,unsigned long handle,
                  unsigned long page,rg_offset address,unsigned width,
                  unsigned writing,rg_u8 *byte)
{
    PAL_Win31PageResult rc=pal_win31_page_fault(map,handle,page);
    const RG_VideoVm *entry;
    PAL_VgaGuestVm *guest;
    PAL_VgaGuestResult result;
    rg_u8 value;
    if(rc==PAL_WIN31_PAGE_BAD_FRAME || rc==PAL_WIN31_PAGE_OUTSIDE) return rc;
    if(!byte || !lookup || writing>1u || address/4096UL!=page)
        return PAL_WIN31_PAGE_BAD_FRAME;
    if(width!=1u) return PAL_WIN31_PAGE_UNSUPPORTED;
    if(rc!=PAL_WIN31_PAGE_NEEDS_DECODE) return rc;
    entry=rg_video_vm_find(map->registry,handle);
    if(!entry) return PAL_WIN31_PAGE_DENIED;
    guest=pal_win31_guest_binding(map,lookup,cookie,entry->ref);
    if(!guest) return PAL_WIN31_PAGE_DENIED;
    if(writing) result=pal_vga_guest_vm_write(guest,address,*byte);
    else {
        result=pal_vga_guest_vm_read(guest,address,&value);
        if(result==PAL_VGA_GUEST_OK) *byte=value;
    }
    switch(result) {
    case PAL_VGA_GUEST_OK: return PAL_WIN31_PAGE_HANDLED;
    case PAL_VGA_GUEST_UNSUPPORTED: return PAL_WIN31_PAGE_UNSUPPORTED;
    case PAL_VGA_GUEST_IMAGE_FAULT: return PAL_WIN31_PAGE_IMAGE_FAULT;
    default: return PAL_WIN31_PAGE_DENIED;
    }
}

typedef struct PageFetch {
    RG_V86Fetch fetch;
    void *cookie;
} PageFetch;

static int conventional_fetch(void *cookie,rg_offset address,rg_u8 *value)
{
    PageFetch *f=(PageFetch *)cookie;
    /* Cannot fetch through a trapped video aperture or ROM. Real
     * VMM adapter must independently prove the conventional PTE. */
    return address<0xa0000UL && f->fetch(f->cookie,address,value);
}

PAL_Win31PageResult pal_win31_page_instruction(const RG_VideoMap *map,
                  PAL_Win31GuestLookup lookup,void *cookie,RG_VideoVmRef ref,
                  unsigned long page,RG_V86Frame *frame,
                  RG_V86Fetch fetch,void *fetch_cookie)
{
    PAL_Win31PageResult rc=pal_win31_page_fault(map,ref.handle,page);
    RG_V86Decode decoded;
    RG_V86Byte b;
    PageFetch code;
    if(rc!=PAL_WIN31_PAGE_NEEDS_DECODE) return rc;
    if(!frame || !fetch || !lookup) return PAL_WIN31_PAGE_BAD_FRAME;
    if(!rg_video_map_guest(map,ref)) return PAL_WIN31_PAGE_DENIED;
    code.fetch=fetch; code.cookie=fetch_cookie;
    decoded=rg_v86_byte_decode(frame,conventional_fetch,&code,&b);
    if(decoded==RG_V86_DECODE_FRAME) return PAL_WIN31_PAGE_BAD_FRAME;
    if(decoded!=RG_V86_DECODE_OK) return PAL_WIN31_PAGE_UNSUPPORTED;
    if(b.address/4096UL!=page) return PAL_WIN31_PAGE_BAD_FRAME;
    rc=pal_win31_page_byte(map,lookup,cookie,ref.handle,page,b.address,
                           1u,b.writing,&b.value);
    if(rc!=PAL_WIN31_PAGE_HANDLED) return rc;
    rg_v86_byte_retire(frame,&b,b.value);
    return PAL_WIN31_PAGE_RETIRED;
}
