/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_transition.h"

static int associated(const RG_VideoTransition *t)
{
    const RG_VideoVmRegistry *r;
    if(!t || !t->map || !t->producer || !t->map->registry) return 0;
    r=t->map->registry;
    return r->system && t->producer->registry==r &&
           rg_video_vm_resolve(r,t->producer->system)==r->system &&
           (!t->producer->map || t->producer->map==t->map);
}
static int eligible(const RG_VideoTransition *t,const RG_VideoVmRef *ref)
{
    return rg_video_map_ready(t->map) && (!ref ||
        rg_video_map_physical(t->map,*ref) || rg_video_map_guest(t->map,*ref));
}
void rg_video_transition_fault(RG_VideoTransition *t)
{
    if(t && t->phase!=RG_TRANS_EMPTY && t->phase!=RG_TRANS_CLOSED) {
        rg_video_producer_fault(t->producer);
        t->phase=RG_TRANS_FAULT;
    }
}
void rg_video_transition_close(RG_VideoTransition *t)
{
    if(t && t->phase!=RG_TRANS_EMPTY && t->phase!=RG_TRANS_CLOSED) {
        rg_video_producer_fault(t->producer);
        t->phase=RG_TRANS_CLOSED;
    }
}
static RG_VideoTransitionResult fail(RG_VideoTransition *t)
{
    rg_video_transition_fault(t);
    return RG_TRANS_FAILED;
}
int rg_video_transition_bind(RG_VideoTransition *t,RG_VideoMap *m,RG_VideoProducer *p)
{
    if(!t || t->phase!=RG_TRANS_EMPTY || t->map || t->producer ||
       !m || !p || !rg_video_map_ready(m)) return 0;
    t->map=m; t->producer=p;
    if(!associated(t) ||
       (!rg_video_producer_drained(p,m->registry) &&
        !(p->phase==RG_PRODUCER_OPEN && p->map==m &&
          rg_video_map_physical(m,p->system) &&
          (!p->active || rg_video_producer_active(p,p->active))))) {
        t->map=0; t->producer=0; return 0;
    }
    t->phase=RG_TRANS_IDLE; t->map_result=RG_MAP_OK;
    return 1;
}
RG_VideoTransitionResult rg_video_transition_poll(RG_VideoTransition *t)
{
    if(!t || t->phase==RG_TRANS_EMPTY) return RG_TRANS_INVALID;
    if(t->phase==RG_TRANS_FAULT || t->phase==RG_TRANS_CLOSED) return RG_TRANS_FAILED;
    if(!associated(t) || !rg_video_map_ready(t->map) ||
       t->producer->phase==RG_PRODUCER_FAULT) return fail(t);
    if(t->phase==RG_TRANS_IDLE) return RG_TRANS_NONE;
    if(t->phase!=RG_TRANS_DRAIN && t->phase!=RG_TRANS_READY) return fail(t);
    if(rg_video_producer_drain(t->producer) &&
       rg_video_producer_drained(t->producer,t->map->registry)) {
        t->phase=RG_TRANS_READY;
        return RG_TRANS_PENDING;
    }
    if(t->producer->phase==RG_PRODUCER_DRAINING &&
       rg_video_producer_active(t->producer,t->producer->active)) {
        t->phase=RG_TRANS_DRAIN;
        return RG_TRANS_WAIT;
    }
    return fail(t);
}
RG_VideoTransitionResult rg_video_transition_request(RG_VideoTransition *t,
                                                     const RG_VideoVmRef *ref)
{
    if(!t || t->phase==RG_TRANS_EMPTY) return RG_TRANS_INVALID;
    if(t->phase==RG_TRANS_FAULT || t->phase==RG_TRANS_CLOSED) return RG_TRANS_FAILED;
    if(t->phase==RG_TRANS_APPLYING || !associated(t) || !rg_video_map_ready(t->map))
        return fail(t);
    if(!eligible(t,ref)) return RG_TRANS_INVALID;
    t->has_target=ref!=0;
    if(ref) t->target=*ref;
    else t->target.handle=t->target.generation=0;
    t->phase=RG_TRANS_DRAIN;
    return rg_video_transition_poll(t);
}
RG_VideoTransitionResult rg_video_transition_apply(RG_VideoTransition *t,
                                           RG_VideoTransitionRoutes routes,void *cookie)
{
    RG_VideoVmRef ref;
    const RG_VideoVmRef *wanted;
    if(!t || t->phase==RG_TRANS_EMPTY) return RG_TRANS_INVALID;
    if(t->phase==RG_TRANS_FAULT || t->phase==RG_TRANS_CLOSED) return RG_TRANS_FAILED;
    /* Never run from a focus or PM callback while producer still active. */
    if(t->phase==RG_TRANS_DRAIN) return RG_TRANS_WAIT;
    if(t->phase!=RG_TRANS_READY || !routes || !associated(t) ||
       !rg_video_producer_drained(t->producer,t->map->registry)) return fail(t);
    ref=t->target; wanted=t->has_target?&ref:0;
    if(!eligible(t,wanted)) return fail(t); /* stale generation: no fallback */
    t->phase=RG_TRANS_APPLYING;
    t->map_result=rg_video_map_select(t->map,wanted);
    if(t->phase!=RG_TRANS_APPLYING || t->map_result!=RG_MAP_OK ||
       !routes(cookie,wanted) || t->phase!=RG_TRANS_APPLYING ||
       !associated(t) || !rg_video_map_ready(t->map) ||
       !rg_video_producer_drained(t->producer,t->map->registry))
        return fail(t);
    /* Map policy must agree with exact requested physical selection. */
    if(wanted ? !rg_video_map_physical(t->map,ref) :
          t->map->registry->owner->current!=0) return fail(t);
    if(wanted && ref.handle==t->producer->system.handle &&
       ref.generation==t->producer->system.generation &&
       !rg_video_producer_open(t->producer,t->map)) return fail(t);
    t->has_target=0; t->target.handle=t->target.generation=0;
    t->phase=RG_TRANS_IDLE;
    return RG_TRANS_DONE;
}
