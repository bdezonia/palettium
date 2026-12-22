/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_fence.h"
#include <limits.h>
#ifdef __WATCOMC__
typedef char fence_dword[sizeof(unsigned long)==4?1:-1];
typedef char fence_crit[sizeof(PAL_VddCritState)==12?1:-1];
#endif

#define U32MAX 0xffffffffUL
#define ACCESS_BITS 7UL

static int valid(unsigned long v)
{
#if ULONG_MAX > 0xffffffffUL
    return v && v<=U32MAX;
#else
    return v!=0;
#endif
}
static PAL_VddFenceResult finish(PAL_VddFenceReport *r,PAL_VddFenceResult rc)
{
    r->result=rc;
    return rc;
}
static int live(const PAL_Win31VddFence *c)
{
    return c->control && (c->control->stage==PAL_VDD_START_SYSTEM_INIT ||
                         c->control->stage==PAL_VDD_START_SYSTEM) &&
           pal_win31_vdd_native_registered(c->control->native);
}
static int scope_ok(const PAL_Win31VddFence *c,const PAL_VddFenceReport *r)
{
    return c->scope(c->scope_cookie,r->current) &&
           !pal_vdd_sched_reentry() &&
           pal_vdd_sched_current()==r->current && live(c) &&
           rg_video_producer_drained(c->producer,c->registry);
}
static int registry_count(const RG_VideoVmRegistry *reg,unsigned long *n)
{
    const RG_VideoVm *p,*fast,*slow;
    if(!reg || !reg->system || !reg->owner) return 0;
    /* Robust against accidental cycles: don't spin in ring 0. */
    slow=fast=reg->head;
    while(fast && fast->next) {
        slow=slow->next; fast=fast->next->next;
        if(slow==fast) return 0;
    }
    *n=0;
    for(p=reg->head;p;p=p->next) {
        if(!valid(p->ref.handle) || !valid(p->ref.generation) ||
           p->ref.generation>reg->last_generation ||
           rg_video_vm_find(reg,p->ref.handle)!=p ||
           rg_video_vm_resolve(reg,p->ref)!=p ||
           *n==U32MAX) return 0;
        ++*n;
    }
    return *n && rg_video_vm_find(reg,reg->system->ref.handle)==reg->system;
}
/* VMM circular list order is not registry order. Under the required
 * stable scope, each successor is deterministic. Check exact length
 * and membership before touching any native handle/address. */
static PAL_VddFenceResult walk_roster(const PAL_Win31VddFence *c,PAL_VddFenceReport *r,
                                       unsigned long joining)
{
    unsigned long vm=r->current,i;
    for(i=0;i<r->expected;++i) {
        r->vm=vm;
        if(!scope_ok(c,r)) return PAL_VDD_FENCE_SCOPE;
        if(!valid(vm) || (vm!=joining && !rg_video_vm_find(c->registry,vm)) ||
           (i && vm==r->current)) return PAL_VDD_FENCE_ROSTER;
        vm=pal_vdd_sched_next(vm);
    }
    r->vm=vm;
    if(!scope_ok(c,r)) return PAL_VDD_FENCE_SCOPE;
    return vm==r->current?PAL_VDD_FENCE_V86_CLOSED:PAL_VDD_FENCE_ROSTER;
}
static PAL_VddFenceResult roster(const PAL_Win31VddFence *c,PAL_VddFenceReport *r)
{
    return walk_roster(c,r,0);
}
static PAL_VddFenceResult readback(const PAL_Win31VddFence *c,PAL_VddFenceReport *r,
                                   unsigned long vm)
{
    unsigned i;
    unsigned long pte[PAL_VDD_APERTURE_COUNT];
    if(!scope_ok(c,r)) return PAL_VDD_FENCE_SCOPE;
    for(i=0;i<PAL_VDD_APERTURE_COUNT;++i) pte[i]=ACCESS_BITS;
    if(!pal_vdd_os_v86_ptes(vm,pte)) return PAL_VDD_FENCE_READBACK;
    if(!scope_ok(c,r)) return PAL_VDD_FENCE_SCOPE;
    for(i=0;i<PAL_VDD_APERTURE_COUNT;++i) {
        if(
#if ULONG_MAX > 0xffffffffUL
           pte[i]>U32MAX ||
#endif
           (pte[i]&ACCESS_BITS)!=0) {
            r->page=PAL_VDD_APERTURE_FIRST+i;
            r->pte_alias=vm?1u:2u; r->observed_pte=pte[i];
            return PAL_VDD_FENCE_READBACK;
        }
    }
    return PAL_VDD_FENCE_V86_CLOSED;
}
/* Same preflight for a mutating fence and a read-only audit. */
static PAL_VddFenceResult begin_roster(const PAL_Win31VddFence *c,PAL_VddFenceReport *r,
                                       unsigned long joining)
{
    if(!r) return PAL_VDD_FENCE_INPUT;
    r->result=PAL_VDD_FENCE_INPUT; r->current=r->vm=0;
    r->expected=r->attempted=r->modified=r->verified=r->trap_requests=0;
    r->page=r->low_verified=r->pte_alias=0; r->observed_pte=0;
    r->critical.vm=r->critical.claims=r->critical.boosted=0;
    if(!c || !c->registry || !c->producer || !c->scope || !live(c))
        return finish(r,PAL_VDD_FENCE_INPUT);
    if(c->producer->registry!=c->registry ||
       c->producer->phase!=RG_PRODUCER_DRAINED || c->producer->active)
        return finish(r,PAL_VDD_FENCE_DEFER);
    /* No registry traversal until the platform certifies serialization.
     * Only asynchronous scalar observations before this proof. */
    r->current=pal_vdd_sched_current();
    if(!valid(r->current) || !c->scope(c->scope_cookie,r->current) ||
       pal_vdd_sched_reentry() || pal_vdd_sched_current()!=r->current)
        return finish(r,PAL_VDD_FENCE_SCOPE);
    if(!registry_count(c->registry,&r->expected) ||
       (r->current!=joining && !rg_video_vm_find(c->registry,r->current)) ||
       c->registry->system->ref.handle!=c->control->native->system ||
       pal_vdd_os_system()!=c->control->native->system)
        return finish(r,PAL_VDD_FENCE_ROSTER);
    if(!scope_ok(c,r)) return finish(r,PAL_VDD_FENCE_SCOPE);
    if(joining) {
        if(!valid(joining) || rg_video_vm_find(c->registry,joining) ||
           r->expected==U32MAX) return finish(r,PAL_VDD_FENCE_ROSTER);
        ++r->expected;
    }
    return finish(r,walk_roster(c,r,joining));
}
static PAL_VddFenceResult begin(const PAL_Win31VddFence *c,PAL_VddFenceReport *r)
{
    return begin_roster(c,r,0);
}
int pal_win31_vdd_roster_adding(const PAL_Win31VddFence *c,unsigned long joining)
{
    PAL_VddFenceReport r;
    return joining && begin_roster(c,&r,joining)==PAL_VDD_FENCE_V86_CLOSED;
}
int pal_win31_vdd_roster_matches(const PAL_Win31VddFence *c,unsigned long vm)
{
    PAL_VddFenceReport r;
    return begin(c,&r)==PAL_VDD_FENCE_V86_CLOSED && r.current==vm;
}
static PAL_VddFenceResult all_ptes(const PAL_Win31VddFence *c,PAL_VddFenceReport *r)
{
    const RG_VideoVm *p;
    PAL_VddFenceResult rc;
    rc=roster(c,r);
    if(rc!=PAL_VDD_FENCE_V86_CLOSED) return finish(r,rc);
    for(p=c->registry->head;p;p=p->next) {
        r->vm=p->ref.handle;
        rc=readback(c,r,r->vm);
        if(rc!=PAL_VDD_FENCE_V86_CLOSED) return finish(r,rc);
        ++r->verified;
    }
    r->vm=r->current;
    rc=readback(c,r,0); /* actual current low alias */
    if(rc!=PAL_VDD_FENCE_V86_CLOSED) return finish(r,rc);
    r->low_verified=1;
    rc=roster(c,r);
    if(rc!=PAL_VDD_FENCE_V86_CLOSED) return finish(r,rc);
    return finish(r,PAL_VDD_FENCE_V86_CLOSED);
}
PAL_VddFenceResult pal_win31_vdd_audit_v86(const PAL_Win31VddFence *c,
                                      PAL_VddFenceReport *r)
{
    PAL_VddFenceResult rc;
    if(!r) return PAL_VDD_FENCE_INPUT;
    rc=begin(c,r);
    if(rc!=PAL_VDD_FENCE_V86_CLOSED) return rc;
    return all_ptes(c,r);
}
PAL_VddFenceResult pal_win31_vdd_fence_v86(const PAL_Win31VddFence *c,
                                         PAL_VddFenceReport *r)
{
    const RG_VideoVm *p;
    const PAL_VgaResourcePorts *ports;
    PAL_VddFenceResult rc;
    unsigned i;
    rc=begin(c,r);
    if(rc!=PAL_VDD_FENCE_V86_CLOSED) return rc;
    pal_vdd_sched_critical(&r->critical);
    rc=roster(c,r);
    if(rc!=PAL_VDD_FENCE_V86_CLOSED) return finish(r,rc);
    ports=&c->control->native->resources.ports;
    for(p=c->registry->head;p;p=p->next) {
        r->vm=p->ref.handle;
        if(!scope_ok(c,r)) return finish(r,PAL_VDD_FENCE_SCOPE);
        ++r->attempted; /* unsuccessful modify may still have effects */
        if(!pal_vdd_os_close_v86(r->vm)) return finish(r,PAL_VDD_FENCE_MODIFY);
        ++r->modified;
        for(i=0;i<ports->count;++i) {
            if(!scope_ok(c,r)) return finish(r,PAL_VDD_FENCE_SCOPE);
            if(r->trap_requests==U32MAX) return finish(r,PAL_VDD_FENCE_SCOPE);
            pal_vdd_os_trap_local(r->vm,ports->port[i]);
            ++r->trap_requests; /* the service has NO success result */
        }
    }
    return all_ptes(c,r);
}

/* Standard VDD route: physical identity mapping for the current owner
 * only. The selected board's registered A0..BF aperture must be solely
 * owned by this VDD (including its decoded/nondecoded addresses).
 * All pages of other VMs remain inaccessible. No client descriptor
 * creation or modification; ordinary KERNEL selector remains intact. */
static PAL_VddFenceResult owner_ptes(const PAL_Win31VddFence *c,
    PAL_VddFenceReport *r,unsigned long vm,int owner,unsigned page,int after)
{
    unsigned i;
    unsigned long pte[PAL_VDD_APERTURE_COUNT],want;
    if(!scope_ok(c,r)) return PAL_VDD_FENCE_SCOPE;
    for(i=0;i<PAL_VDD_APERTURE_COUNT;++i) pte[i]=U32MAX;
    if(!pal_vdd_os_v86_ptes(vm,pte)) return PAL_VDD_FENCE_READBACK;
    if(!scope_ok(c,r)) return PAL_VDD_FENCE_SCOPE;
    for(i=0;i<PAL_VDD_APERTURE_COUNT;++i) {
        int denied=(pte[i]&ACCESS_BITS)==0;
        want=((PAL_VDD_APERTURE_FIRST+(unsigned long)i)<<12)|ACCESS_BITS;
        if(
#if ULONG_MAX > 0xffffffffUL
            pte[i]>U32MAX ||
#endif
            (!owner ? !denied :
             (PAL_VDD_APERTURE_FIRST+i==page ?
                (after ? (pte[i]&0xfffff007UL)!=want : !denied) :
                (!denied && (pte[i]&0xfffff007UL)!=want)))) {
            r->page=PAL_VDD_APERTURE_FIRST+i;
            r->pte_alias=vm?1u:2u; r->observed_pte=pte[i];
            return PAL_VDD_FENCE_READBACK;
        }
    }
    return PAL_VDD_FENCE_V86_CLOSED;
}
static PAL_VddFenceResult all_owner_ptes(const PAL_Win31VddFence *c,
    PAL_VddFenceReport *r,unsigned page,int after)
{
    const RG_VideoVm *p;
    PAL_VddFenceResult rc=roster(c,r);
    if(rc!=PAL_VDD_FENCE_V86_CLOSED) return finish(r,rc);
    r->verified=0; r->low_verified=0;
    for(p=c->registry->head;p;p=p->next) {
        r->vm=p->ref.handle;
        rc=owner_ptes(c,r,r->vm,r->vm==r->current,page,after);
        if(rc!=PAL_VDD_FENCE_V86_CLOSED) return finish(r,rc);
        ++r->verified;
    }
    r->vm=r->current;
    rc=owner_ptes(c,r,0,1,page,after);
    if(rc!=PAL_VDD_FENCE_V86_CLOSED) return finish(r,rc);
    r->low_verified=1;
    return finish(r,roster(c,r));
}
PAL_VddFenceResult pal_win31_vdd_owner_page(const PAL_Win31VddFence *c,
    const RG_VideoMap *map,unsigned long vm,unsigned long page,PAL_VddFenceReport *r)
{
    PAL_VddFenceResult rc;
    const RG_VideoVm *entry;
    RG_VideoVmRef ref;
    if(!r) return PAL_VDD_FENCE_INPUT;
    if(!c || !map || map->registry!=c->registry ||
       page<PAL_VDD_APERTURE_FIRST ||
       page>=PAL_VDD_APERTURE_FIRST+PAL_VDD_APERTURE_COUNT)
        return finish(r,PAL_VDD_FENCE_INPUT);
    rc=begin(c,r);
    if(rc!=PAL_VDD_FENCE_V86_CLOSED) return rc;
    if(vm!=r->current || c->control->stage!=PAL_VDD_START_SYSTEM ||
       !rg_video_map_ready(map) || !(entry=rg_video_vm_find(c->registry,vm)) ||
       !rg_video_map_physical(map,entry->ref))
        return finish(r,PAL_VDD_FENCE_SCOPE);
    ref=entry->ref;
    rc=all_owner_ptes(c,r,(unsigned)page,0);
    if(rc!=PAL_VDD_FENCE_V86_CLOSED) return rc;
    if(!scope_ok(c,r) || !rg_video_map_physical(map,ref))
        return finish(r,PAL_VDD_FENCE_SCOPE);
    r->vm=vm; r->page=(unsigned)page; ++r->attempted;
    if(!pal_vdd_os_map_owner_page(vm,(unsigned)page))
        return finish(r,PAL_VDD_FENCE_MODIFY);
    ++r->modified; r->page=0;
    rc=all_owner_ptes(c,r,(unsigned)page,1);
    if(rc!=PAL_VDD_FENCE_V86_CLOSED) return rc;
    if(!scope_ok(c,r) || !rg_video_map_physical(map,ref))
        return finish(r,PAL_VDD_FENCE_SCOPE);
    return finish(r,PAL_VDD_FENCE_OWNER_PAGE);
}
