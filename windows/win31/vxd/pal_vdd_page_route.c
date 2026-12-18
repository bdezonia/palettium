/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_lab_trace.h"
#include "pal_vdd_ingress.h"
#include "pal_vdd_page_route.h"
PAL_Win31VddPageRoute pal_vdd_page_route;

int pal_win31_vdd_page_route_bind(PAL_Win31VddPageRoute *p,
    RG_VideoMap *map,PAL_Win31VddContext *context,
    PAL_Win31GuestLookup lookup,void *lookup_cookie,
    const PAL_Win31V86Io *client,PAL_Win31PageScope scope,void *scope_cookie)
{
    if(!p || p->map || p->failed || p->busy || !rg_video_map_ready(map) ||
       !context || !context->fence || context->fence->registry!=map->registry ||
       !lookup || !client || !client->current || !client->locate ||
       !client->pte || !client->read || !client->write32 || !scope) return 0;
    p->map=map; p->context=context; p->fence=context->fence;
    p->lookup=lookup; p->lookup_cookie=lookup_cookie;
    p->client=client; p->retire_scope=scope; p->retire_cookie=scope_cookie;
    return 1;
}
static int scope(PAL_Win31VddPageRoute *p,unsigned long vm)
{
    return p && !p->failed && p->fence && p->map && p->context &&
           p->context->fence==p->fence && p->fence->registry==p->map->registry &&
           p->fence->control && p->fence->control->stage==PAL_VDD_START_SYSTEM &&
           pal_win31_vdd_native_registered(p->fence->control->native) &&
           p->fence->scope && !pal_vdd_sched_reentry() &&
           pal_vdd_sched_current()==vm && p->fence->scope(p->fence->scope_cookie,vm) &&
           rg_video_producer_drained(p->fence->producer,p->fence->registry) &&
           rg_video_map_ready(p->map);
}
/* Repeat real callback, exact generation, and both independent
 * scope proofs through native code/frame and event publication.
 * A direct-map proof alone is not permission to retire a MOV. */
static int retirement(void *cookie,RG_VideoVmRef ref)
{
    PAL_Win31VddPageRoute *p=cookie;
    return p && p->busy && ref.handle==p->active.handle &&
           ref.generation==p->active.generation && scope(p,ref.handle) &&
           rg_video_vm_resolve(p->map->registry,ref) && p->retire_scope &&
           p->retire_scope(p->retire_cookie,ref) && scope(p,ref.handle);
}
static int fail(PAL_Win31VddPageRoute *p,int attempted)
{
    if(p) {
        p->failed=1;
        if(attempted) {
            /* Possible physical mapping, event or native publication:
             * no further hardware/VMM services here. */
            pal_win31_vdd_context_quarantine(p->context);
            rg_video_map_quarantine(p->map);
        }
    }
    return 0;
}
int pal_win31_vdd_page_route_resolve(PAL_Win31VddPageRoute *p,
                                    unsigned long page,unsigned long vm)
{
    const RG_VideoVm *entry;
    PAL_VddFenceResult rc;
    int ok=0,attempted=0;
    if(!p || p->busy || page<PAL_VDD_APERTURE_FIRST ||
       page>=PAL_VDD_APERTURE_FIRST+PAL_VDD_APERTURE_COUNT ||
       !scope(p,vm) || !(entry=rg_video_vm_find(p->map->registry,vm)))
        return fail(p,p && p->busy);
    p->busy=1; p->active=entry->ref;
    p->admission=PAL_VGA_ADMIT_UNPROVEN;
    p->completion=pal_win31_page_fault(p->map,vm,page);
    if(p->completion==PAL_WIN31_PAGE_NEEDS_PHYSICAL &&
       pal_win31_vdd_context_owner(p->context,p->map,vm)) {
        p->admission=pal_win31_vdd_context_page(p->context,page);
        if(p->admission==PAL_VGA_ADMIT_DIRECT) {
            rc=pal_win31_vdd_owner_page(p->fence,p->map,vm,page,&p->report);
            attempted=p->report.attempted!=0;
            ok=rc==PAL_VDD_FENCE_OWNER_PAGE;
        } else if(p->admission==PAL_VGA_ADMIT_MEDIATE && p->client && p->retire_scope) {
            /* Existing guarded transaction rechecks pure admission;
             * no extra physical page or retry after retirement. RF
             * remains refused pending separate native qualification. */
            p->completion=pal_win31_page_native_owner_instruction(p->map,
                p->context,p->active,page,p->client,retirement,p,0);
            attempted=p->completion==PAL_WIN31_PAGE_TERMINAL;
            ok=p->completion==PAL_WIN31_PAGE_NATIVE_RETIRED;
        }
    } else if(p->completion==PAL_WIN31_PAGE_NEEDS_DECODE &&
              p->client && p->lookup && p->retire_scope) {
        p->completion=pal_win31_page_native_instruction(p->map,p->lookup,
            p->lookup_cookie,p->active,page,p->client,retirement,p,0);
        attempted=p->completion==PAL_WIN31_PAGE_TERMINAL;
        ok=p->completion==PAL_WIN31_PAGE_NATIVE_RETIRED;
    }
    /* A consumed result is terminal on any final scope loss. No
     * native callback can return successfully after a partial grant. */
    if(ok && !scope(p,vm)) { ok=0; attempted=1; }
    p->active.handle=p->active.generation=0; p->busy=0;
    return ok?1:fail(p,attempted);
}
int PAL_LIFE_CALL pal_vdd_page_resolve_native(unsigned long page,unsigned long vm)
{
    int ok;
    if(!pal_win31_vdd_ingress_enter(PAL_VDD_INGRESS_PAGE,vm,page,0)) { PAL_TRACE(0x60u,page); PAL_TRACE_FREEZE(2u); return 0; }
    ok=pal_win31_vdd_page_route_resolve(&pal_vdd_page_route,page,vm);
    ok=pal_win31_vdd_ingress_leave(PAL_VDD_INGRESS_PAGE) && ok;
    if(!ok) { PAL_TRACE(0x60u,page); PAL_TRACE_FREEZE(2u); }
    return ok;
}
