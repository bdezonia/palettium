/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_map.h"
#include <stddef.h>

static RG_VideoMapResult fail(RG_VideoMap *m,RG_VideoMapResult rc)
{
    m->phase=RG_MAP_FAULT;
    return rc;
}
static RG_VideoMapResult begin(RG_VideoMap *m)
{
    m->phase=RG_MAP_BUSY;
    m->last_owner_result=RG_VIDEO_OK;
    if(!m->ops.fence(m->cookie)) return fail(m,RG_MAP_FENCE_FAILED);
    return RG_MAP_OK;
}
static RG_VideoMapResult finish(RG_VideoMap *m,RG_VideoResult rc)
{
    const RG_VideoVm *p;
    const RG_VideoVmRef *ref=NULL;
    m->last_owner_result=rc;
    if(rc!=RG_VIDEO_OK) return fail(m,RG_MAP_OWNER_FAILED);
    /* Never publish an unregistered or non-runnable physical owner. */
    if(m->registry->owner->current) {
        for(p=m->registry->head;p;p=p->next)
            if(p->slot==m->registry->owner->current) {
                if(!rg_video_vm_physical(m->registry,p->ref)) {
                    m->last_owner_result=RG_VIDEO_INVALID;
                    return fail(m,RG_MAP_OWNER_FAILED);
                }
                ref=&p->ref; break;
            }
        if(!ref) {
            m->last_owner_result=RG_VIDEO_INVALID;
            return fail(m,RG_MAP_OWNER_FAILED);
        }
    }
    if(!m->ops.arm(m->cookie,ref)) {
        /* Best effort to remove partially armed routes. Remain faulted
         * even if this succeeds; scheduling is still forbidden. */
        (void)m->ops.fence(m->cookie);
        return fail(m,RG_MAP_ARM_FAILED);
    }
    m->phase=RG_MAP_READY;
    return RG_MAP_OK;
}
static RG_VideoMapResult can_change(const RG_VideoMap *m)
{
    if(!m || !m->registry || m->phase==RG_MAP_UNINITIALIZED) return RG_MAP_INVALID;
    if(m->phase==RG_MAP_BUSY) return RG_MAP_IN_PROGRESS;
    if(m->phase!=RG_MAP_READY) return RG_MAP_FAULTED;
    return RG_MAP_OK;
}
static int init_valid(const RG_VideoMap *m,const RG_VideoVmRegistry *r,
                      const RG_VideoMapOps *ops)
{
    return m && m->phase==RG_MAP_UNINITIALIZED && r && r->owner &&
           r->owner->phase==RG_VIDEO_IDLE && !r->owner->current &&
           ops && ops->fence && ops->arm;
}
static void setup(RG_VideoMap *m,RG_VideoVmRegistry *r,
                 const RG_VideoMapOps *ops,void *cookie)
{
    m->registry=r; m->ops=*ops; m->cookie=cookie; m->pending_halt=0;
}
RG_VideoMapResult rg_video_map_init(RG_VideoMap *m,RG_VideoVmRegistry *r,
                                   const RG_VideoMapOps *ops,void *cookie)
{
    RG_VideoMapResult rc;
    if(!init_valid(m,r,ops)) return RG_MAP_INVALID;
    setup(m,r,ops,cookie);
    rc=begin(m);
    return rc==RG_MAP_OK?finish(m,RG_VIDEO_OK):rc;
}

RG_VideoMapResult rg_video_map_bootstrap(RG_VideoMap *m,RG_VideoVmRegistry *r,
    const RG_VideoMapOps *ops,void *cookie,RG_VideoVmRef ref,
    const RG_VideoBootOps *boot,void *boot_cookie)
{
    RG_VideoMapResult rc;
    RG_VideoResult result;
    if(!init_valid(m,r,ops) || !boot || !boot->authorize || !boot->capture ||
       !rg_video_vm_bootstrap_eligible(r,ref)) return RG_MAP_INVALID;
    /* Authorization is a pure, serialized policy check. It MUST precede
     * even the route fence; a companion must never alter OEM mappings. */
    setup(m,r,ops,cookie);
    m->phase=RG_MAP_BUSY; m->last_owner_result=RG_VIDEO_OK;
    if(!boot->authorize(boot_cookie,ref)) {
        m->registry=NULL; m->cookie=NULL; m->ops.fence=NULL; m->ops.arm=NULL;
        m->phase=RG_MAP_UNINITIALIZED;
        return RG_MAP_AUTHORITY_REFUSED;
    }
    rc=begin(m);
    if(rc!=RG_MAP_OK) return rc;
    result=rg_video_vm_capture_initial(r,ref,boot->capture,boot_cookie);
    if(result==RG_VIDEO_OK) result=rg_video_vm_ready(r,ref);
    /* This is the normal restore path. An initial captured snapshot
     * may describe deliberately normalized phases/latches; it cannot
     * be made live by merely granting the original hardware state. */
    if(result==RG_VIDEO_OK) result=rg_video_vm_select(r,&ref);
    return finish(m,result);
}
RG_VideoMapResult rg_video_map_select(RG_VideoMap *m,const RG_VideoVmRef *ref)
{
    RG_VideoMapResult rc=can_change(m);
    const RG_VideoVm *p;
    if(rc!=RG_MAP_OK) return rc;
    if(ref) {
        p=rg_video_vm_resolve(m->registry,*ref);
        if(!p || p->state!=RG_VM_RUNNABLE) return RG_MAP_INVALID;
        if(rg_video_vm_physical(m->registry,*ref)) return RG_MAP_OK;
        if(!rg_video_vm_guest(m->registry,*ref)) return RG_MAP_INVALID;
    } else if(m->registry->owner->phase==RG_VIDEO_IDLE) return RG_MAP_OK;
    rc=begin(m);
    return rc==RG_MAP_OK?finish(m,rg_video_vm_select(m->registry,ref)):rc;
}
/* A failed fence has not delivered a non-failable lifecycle event.
 * Keep the exact generation until recovery has fenced again. */
static RG_VideoResult deliver_halt(RG_VideoMap *m)
{
    RG_VideoResult rc=m->pending_halt==2u?
        rg_video_vm_stop(m->registry,m->pending_ref):
        rg_video_vm_suspend(m->registry,m->pending_ref);
    const RG_VideoVm *p=rg_video_vm_resolve(m->registry,m->pending_ref);
    if(rc==RG_VIDEO_OK || (p && p->state==(m->pending_halt==2u?
                                         RG_VM_STOPPED:RG_VM_SUSPENDED)))
        m->pending_halt=0;
    return rc;
}
static RG_VideoMapResult halt(RG_VideoMap *m,RG_VideoVmRef ref,int stop)
{
    RG_VideoMapResult rc=can_change(m);
    const RG_VideoVm *p;
    if(rc!=RG_MAP_OK) return rc;
    p=rg_video_vm_resolve(m->registry,ref);
    if(!p || (!stop && p->state!=RG_VM_RUNNABLE)) return RG_MAP_INVALID;
    if(stop && p->state==RG_VM_STOPPED) return RG_MAP_OK;
    m->pending_ref=ref; m->pending_halt=stop?2u:1u;
    rc=begin(m);
    if(rc!=RG_MAP_OK) return rc;
    return finish(m,deliver_halt(m));
}
RG_VideoMapResult rg_video_map_suspend(RG_VideoMap *m,RG_VideoVmRef ref)
{
    return halt(m,ref,0);
}
RG_VideoMapResult rg_video_map_stop(RG_VideoMap *m,RG_VideoVmRef ref)
{
    return halt(m,ref,1);
}
RG_VideoMapResult rg_video_map_recover(RG_VideoMap *m)
{
    RG_VideoMapResult rc;
    RG_VideoOwner *owner;
    RG_VideoResult result;
    if(!m || !m->registry) return RG_MAP_INVALID;
    if(m->phase==RG_MAP_BUSY) return RG_MAP_IN_PROGRESS;
    if(m->phase!=RG_MAP_FAULT) return RG_MAP_INVALID;
    rc=begin(m);
    if(rc!=RG_MAP_OK) return rc;
    owner=m->registry->owner;
    if(m->pending_halt) {
        result=deliver_halt(m);
        if(result!=RG_VIDEO_OK) return finish(m,result);
    }
    return finish(m,owner->phase==RG_VIDEO_FAULT?rg_video_recover(owner):
                    rg_video_vm_select(m->registry,NULL));
}
void rg_video_map_quarantine(RG_VideoMap *m)
{
    if(m && m->phase!=RG_MAP_UNINITIALIZED) m->phase=RG_MAP_FAULT;
}
int rg_video_map_ready(const RG_VideoMap *m)
{
    return m && m->registry && m->phase==RG_MAP_READY &&
           (m->registry->owner->phase==RG_VIDEO_IDLE ||
            m->registry->owner->phase==RG_VIDEO_OWNED);
}
RG_VideoContext *rg_video_map_guest(const RG_VideoMap *m,RG_VideoVmRef ref)
{
    return rg_video_map_ready(m)?rg_video_vm_guest(m->registry,ref):NULL;
}
RG_VideoContext *rg_video_map_physical(const RG_VideoMap *m,RG_VideoVmRef ref)
{
    return rg_video_map_ready(m)?rg_video_vm_physical(m->registry,ref):NULL;
}
