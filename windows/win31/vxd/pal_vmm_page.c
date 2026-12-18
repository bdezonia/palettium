/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vmm_page.h"
#include "pal_vdd_context.h"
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

/* Bounded native code witness; every byte is fetched through checked
 * low/high conventional-memory aliases, never an aperture or ROM.
 * Revalidate PFN and bytes immediately before and after the byte event. */
typedef struct NativePage {
    const RG_VideoMap *map;
    PAL_Win31VddContext *live;
    const RG_V86Frame *before;
    unsigned long first_pfn,last_pfn;
    PAL_Win31GuestLookup lookup;
    void *cookie;
    RG_VideoVmRef ref;
    unsigned long page;
    const PAL_Win31V86Io *io;
    PAL_Win31PageScope scope;
    void *scope_cookie;
    PAL_Win31V86Client client;
    unsigned count;
    rg_offset address[15];
    unsigned long frame[15];
    rg_u8 bytes[15];
} NativePage;

static int native_scope(NativePage *p)
{
    const PAL_Win31VddFence *f;
    if(!p->scope || !p->scope(p->scope_cookie,p->ref) ||
       !p->io->current || p->io->current()!=p->ref.handle)
        return 0;
    if(!p->live) return rg_video_map_guest(p->map,p->ref)!=0;
    /* Owner check also runs while the resident bus is ACTIVE, so
     * don't use context_owner's IDLE-only preflight here. */
    f=p->live->fence;
    return f && f->scope && rg_video_map_physical(p->map,p->ref) &&
           f->registry==p->map->registry && f->scope(f->scope_cookie,p->ref.handle) &&
           !pal_vdd_sched_reentry() && pal_vdd_sched_current()==p->ref.handle &&
           rg_video_producer_drained(f->producer,f->registry);
}
static int native_code(NativePage *p,rg_offset a,unsigned long *frame,rg_u8 *value)
{
    if(a<0x10000UL || a>=0xa0000UL || !p->io->read ||
       !pal_win31_v86_alias(p->io,&p->client,a,5UL,frame) || !*frame ||
       (*frame>=0xa0000UL && *frame<0x100000UL)) return 0;
    *value=p->io->read(p->client.high+a);
    return 1;
}
static int native_fetch(void *cookie,rg_offset a,rg_u8 *value)
{
    NativePage *p=cookie;
    unsigned n=p->count;
    if(n>=15u || !native_code(p,a,&p->frame[n],&p->bytes[n])) return 0;
    p->address[n]=a; *value=p->bytes[n]; ++p->count;
    return 1;
}
static int code_unchanged(NativePage *p)
{
    unsigned i;
    unsigned long frame;
    rg_u8 value;
    for(i=0;i<p->count;++i)
        if(!native_code(p,p->address[i],&frame,&value) ||
           frame!=p->frame[i] || value!=p->bytes[i]) return 0;
    return p->count!=0;
}
/* Recheck actual native frame PFNs as well as the current pointer,
 * code PFNs/bytes and serialized exact lifetime. Accessed/dirty bits
 * may change; no assumption about U/S on Win3.1 client frames. */
static int native_guard(void *cookie)
{
    NativePage *p=cookie;
    return native_scope(p) &&
           pal_win31_v86_bind(p->io,&p->client,p->ref.handle,0) &&
           (p->client.first_pte&0xfffff000UL)==p->first_pfn &&
           (p->client.last_pte&0xfffff000UL)==p->last_pfn &&
           pal_win31_v86_closed(p->io,&p->client,p->page) &&
           code_unchanged(p) && native_scope(p);
}
static int original_guard(void *cookie)
{
    NativePage *p=cookie;
    return native_guard(p) &&
           pal_win31_v86_matches(p->io,&p->client,p->page,p->before) &&
           native_guard(p);
}
static int native_event(void *cookie,const RG_V86Byte *b,rg_u8 *value)
{
    NativePage *p=cookie;
    if(!original_guard(p)) return 0;
    if(p->live)
        return pal_win31_vdd_context_byte_checked(p->live,p->map,p->ref,p->page,
                   b->address,1u,b->writing,value,original_guard,p)==PAL_VGA_LIVE_DONE;
    return pal_win31_page_byte(p->map,p->lookup,p->cookie,p->ref.handle,p->page,
                          b->address,1u,b->writing,value)==PAL_WIN31_PAGE_HANDLED;
}
static PAL_Win31PageResult native_instruction(const RG_VideoMap *map,
                  PAL_Win31GuestLookup lookup,void *cookie,PAL_Win31VddContext *live,
                  RG_VideoVmRef ref,unsigned long page,const PAL_Win31V86Io *io,
                  PAL_Win31PageScope scope,void *scope_cookie,unsigned restart_clear)
{
    PAL_Win31PageResult rc=pal_win31_page_fault(map,ref.handle,page);
    NativePage p;
    RG_V86Frame before,decode;
    RG_V86Byte b;
    RG_V86Decode dr;
    PAL_Win31V86Completion done;
    PAL_VgaOwnerAdmission admission;
    if(rc!=(live?PAL_WIN31_PAGE_NEEDS_PHYSICAL:PAL_WIN31_PAGE_NEEDS_DECODE)) return rc;
    if(!io || !scope || (!live && !lookup) || restart_clear>1u) return PAL_WIN31_PAGE_BAD_FRAME;
    if(live) {
        if(!pal_win31_vdd_context_owner(live,map,ref.handle) ||
           !rg_video_map_physical(map,ref)) return PAL_WIN31_PAGE_DENIED;
    }
    p.client.vm=p.client.frame=p.client.high=0;
    p.client.detail=p.client.candidate=p.client.high_candidate=0;
    p.client.callback_frame=p.client.first_pte=p.client.last_pte=0;
    p.count=0; p.map=map; p.lookup=lookup; p.cookie=cookie; p.ref=ref;
    p.live=live; p.before=&before;
    p.page=page; p.io=io; p.scope=scope; p.scope_cookie=scope_cookie;
    if(!native_scope(&p)) return PAL_WIN31_PAGE_DENIED;
    if(live) {
        admission=pal_vga_owner_map_preview(live->owner_map,page*4096UL,&live->scratch);
        if(admission!=PAL_VGA_ADMIT_MEDIATE)
            return admission==PAL_VGA_ADMIT_DIRECT?PAL_WIN31_PAGE_NEEDS_PHYSICAL:
                                                   PAL_WIN31_PAGE_DENIED;
    }
    if(!pal_win31_v86_snapshot(io,&p.client,ref.handle,&before) ||
       !pal_win31_v86_closed(io,&p.client,page)) return PAL_WIN31_PAGE_BAD_FRAME;
    p.first_pfn=p.client.first_pte&0xfffff000UL;
    p.last_pfn=p.client.last_pte&0xfffff000UL;
    decode=before;
    if(restart_clear) decode.flags &= ~0x10000UL;
    dr=rg_v86_byte_decode(&decode,native_fetch,&p,&b);
    if(dr==RG_V86_DECODE_FRAME) return PAL_WIN31_PAGE_BAD_FRAME;
    if(dr!=RG_V86_DECODE_OK) return PAL_WIN31_PAGE_UNSUPPORTED;
    if(b.address/4096UL!=page) return PAL_WIN31_PAGE_BAD_FRAME;
    if(live && !pal_vga_owner_byte_ready(live->owner_map,b.address,b.writing))
        return PAL_WIN31_PAGE_UNSUPPORTED;
    if(!original_guard(&p)) return PAL_WIN31_PAGE_DENIED;
    done=pal_win31_v86_complete_guarded(io,&p.client,page,&before,&b,restart_clear,
                                native_event,&p,native_guard,&p);
    if(done==PAL_V86_COMPLETE_REFUSED) return PAL_WIN31_PAGE_BAD_FRAME;
    if(done!=PAL_V86_COMPLETE_RETIRED || !native_guard(&p))
        return PAL_WIN31_PAGE_TERMINAL;
    return PAL_WIN31_PAGE_NATIVE_RETIRED;
}
PAL_Win31PageResult pal_win31_page_native_instruction(const RG_VideoMap *map,
                  PAL_Win31GuestLookup lookup,void *cookie,RG_VideoVmRef ref,
                  unsigned long page,const PAL_Win31V86Io *io,
                  PAL_Win31PageScope scope,void *scope_cookie,unsigned restart_clear)
{
    return native_instruction(map,lookup,cookie,0,ref,page,io,scope,scope_cookie,restart_clear);
}
PAL_Win31PageResult pal_win31_page_native_owner_instruction(RG_VideoMap *map,
                  PAL_Win31VddContext *live,RG_VideoVmRef ref,unsigned long page,
                  const PAL_Win31V86Io *io,PAL_Win31PageScope scope,void *scope_cookie,
                  unsigned restart_clear)
{
    PAL_Win31PageResult rc;
    if(!live) return PAL_WIN31_PAGE_DENIED;
    rc=native_instruction(map,0,0,live,ref,page,io,scope,scope_cookie,restart_clear);
    if(rc==PAL_WIN31_PAGE_TERMINAL) {
        /* Physical byte may have completed before client proof or
         * publication failed. Do not try it again, capture a
         * possibly uncertain image, or map a fallback page. */
        pal_win31_vdd_context_quarantine(live);
        rg_video_map_quarantine(map);
    }
    return rc;
}
