/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_ingress.h"
#include "pal_vdd_switch.h"
#include "pal_vdd_abi.h"
#include <limits.h>

static int valid(unsigned long v)
{
#if ULONG_MAX > 0xffffffffUL
    return v && v<=0xffffffffUL;
#else
    return v!=0;
#endif
}
static int scope(const PAL_Win31VddSwitch *c,PAL_VddSwitchOrigin origin,
                 unsigned long vm,const PAL_VddControlFrame *f)
{
    return c && c->scope && valid(vm) && c->scope(c->cookie,origin,vm,f) &&
           pal_vdd_sched_current()==vm &&
           (origin!=PAL_SWITCH_EVENT || !pal_vdd_sched_reentry());
}
static int live(const PAL_Win31VddSwitch *c)
{
    const RG_VideoVmRegistry *r;
    if(!c->control || c->control->stage!=PAL_VDD_START_SYSTEM ||
       !pal_win31_vdd_native_registered(c->control->native) ||
       !c->transition || !c->transition->map || !c->transition->producer ||
       !c->routes) return 0;
    r=c->transition->map->registry;
    return r && r->system && r->system->ref.handle==c->control->native->system &&
           pal_vdd_os_system()==r->system->ref.handle &&
           c->transition->producer->registry==r &&
           rg_video_vm_resolve(r,c->transition->producer->system)==r->system;
}
static int fault(PAL_Win31VddSwitch *c)
{
    c->failed=1;
    rg_video_transition_fault(c->transition);
    return 0;
}
/* Scope is already qualified for this whole serialized callback. */
static int schedule(PAL_Win31VddSwitch *c,RG_VideoTransitionResult rc)
{
    unsigned long handle;
    if(rc==RG_TRANS_NONE)
        return c->handle?fault(c):1;
    if(rc!=RG_TRANS_PENDING) return fault(c);
    if(c->handle) return 1; /* latest target captured by same event */
    if(c->ticket>=0xffffffffUL) return fault(c);
    ++c->ticket;
    handle=pal_vdd_os_schedule_switch(c->ticket);
    if(!valid(handle) || c->failed || c->transition->phase!=RG_TRANS_READY)
        return fault(c);
    c->handle=handle;
    return 1;
}
PAL_VddSwitchResult pal_win31_vdd_switch_focus(PAL_Win31VddSwitch *c,
                                               const PAL_VddControlFrame *f)
{
    const RG_VideoVm *target;
    unsigned long current;
    int ok;
    if(!f || f->eax!=PAL_VM_SET_DEVICE_FOCUS ||
       (f->edx && f->edx!=PAL_VDD_DEVICE_ID)) return PAL_SWITCH_IGNORED;
    current=pal_vdd_sched_current();
    if(!scope(c,PAL_SWITCH_FOCUS,current,f)) return PAL_SWITCH_FATAL;
    if(c->closed || c->failed || c->busy || !live(c)) return PAL_SWITCH_FATAL;
    if(!rg_video_producer_drained(c->transition->producer,c->transition->map->registry)) {
        fault(c); return PAL_SWITCH_FATAL;
    }
    target=valid(f->ebx)?rg_video_vm_find(c->transition->map->registry,f->ebx):0;
    if(!target) {
        fault(c); return PAL_SWITCH_FATAL;
    }
    c->busy=1;
    ok=schedule(c,rg_video_transition_request(c->transition,&target->ref));
    c->busy=0;
    return ok?PAL_SWITCH_ACCEPTED:PAL_SWITCH_FATAL;
}
static int event_routes(void *cookie,const RG_VideoVmRef *target)
{
    PAL_Win31VddSwitch *c=(PAL_Win31VddSwitch *)cookie;
    return scope(c,PAL_SWITCH_EVENT,c->event_vm,0) && live(c) &&
           rg_video_producer_drained(c->transition->producer,c->transition->map->registry) &&
           c->routes(c->cookie,target) &&
           scope(c,PAL_SWITCH_EVENT,c->event_vm,0) && live(c) &&
           rg_video_producer_drained(c->transition->producer,c->transition->map->registry);
}
int pal_win31_vdd_switch_event(PAL_Win31VddSwitch *c,unsigned long vm,
                               unsigned long ticket)
{
    int ok;
    if(!c) return 0;
    /* Stale/duplicate callbacks cannot affect a new ticket or
     * dereference a destroyed VM. Context remains resident. */
    if(c->closed || !ticket || ticket!=c->ticket ||
       (!c->handle && !c->busy)) return 1;
    /* This is actual VMM delivery of the matching reference ticket.
     * Callback bookkeeping is serialized independently of exclusive
     * board scope. Consume even when that stronger proof fails.
     * Inline/reentered delivery is terminal, never cancel its handle. */
    c->handle=0;
    if(!scope(c,PAL_SWITCH_EVENT,vm,0)) {
        c->failed=1; return 0; /* no registry or producer mutation */
    }
    if(c->busy || c->failed) return fault(c);
    if(!live(c) || !rg_video_producer_drained(c->transition->producer,c->transition->map->registry) ||
       !rg_video_vm_find(c->transition->map->registry,vm))
        return fault(c);
    c->busy=1; c->event_vm=vm;
    ok=rg_video_transition_apply(c->transition,event_routes,c)==RG_TRANS_DONE;
    c->event_vm=0; c->busy=0;
    return ok?1:fault(c);
}
int pal_win31_vdd_switch_close(PAL_Win31VddSwitch *c)
{
    unsigned long handle,current=pal_vdd_sched_current();
    if(!scope(c,PAL_SWITCH_CLOSE,current,0) || c->busy) return 0;
    if(c->closed) return 1;
    if(!c->transition || !c->transition->producer ||
       c->transition->producer->active) return 0;
    c->closed=1;
    handle=c->handle; c->handle=0;
    rg_video_transition_close(c->transition);
    if(handle) pal_vdd_os_cancel_switch(handle);
    return 1;
}
int PAL_LIFE_CALL pal_vdd_switch_event_native(unsigned long vm,unsigned long ticket)
{
    int ok;
    if(!pal_win31_vdd_ingress_enter(PAL_VDD_INGRESS_SWITCH,vm,ticket,0)) return 0;
    ok=pal_win31_vdd_switch_event(&pal_vdd_switch_context,vm,ticket);
    return pal_win31_vdd_ingress_leave(PAL_VDD_INGRESS_SWITCH) && ok;
}

int pal_win31_vdd_switch_forget(PAL_Win31VddSwitch *c,RG_VideoVmRef ref)
{
    RG_VideoTransition *t;
    unsigned long h;
    if(!c || !live(c) || c->busy || c->closed || c->failed ||
       !rg_video_producer_drained(c->transition->producer,c->transition->map->registry))
        return 0;
    t=c->transition;
    if(t->phase!=RG_TRANS_IDLE && t->phase!=RG_TRANS_READY) return 0;
    if(!t->has_target || t->target.handle!=ref.handle ||
       t->target.generation!=ref.generation) return 1;
    if(t->phase!=RG_TRANS_READY || !c->handle) return 0;
    h=c->handle; c->handle=0;
    t->has_target=0; t->target.handle=t->target.generation=0;
    t->phase=RG_TRANS_IDLE;
    pal_vdd_os_cancel_switch(h);
    return !c->failed && t->phase==RG_TRANS_IDLE;
}
