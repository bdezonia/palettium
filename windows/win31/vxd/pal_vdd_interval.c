/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_interval.h"

static int associated(const PAL_Win31VddInterval *i)
{
    const PAL_Win31VddAperture *a;
    const RG_VideoTransition *t;
    const RG_VideoProducer *p;
    if(!i || !(a=i->aperture) || !(t=i->transition) || !t->map ||
       !(p=t->producer) || !i->grant || !i->complete) return 0;
    return a->map==t->map && a->fence.producer==p &&
        a->fence.registry==t->map->registry && p->registry==t->map->registry &&
        a->system.handle==p->system.handle && a->system.generation==p->system.generation &&
        (!p->map || p->map==t->map);
}
int pal_win31_vdd_interval_closed(const PAL_Win31VddInterval *i)
{
    return associated(i) && !i->token && !i->transition->producer->active &&
        i->aperture->state==PAL_VAP_FENCED && !i->aperture->raw_may_be_mapped;
}
int pal_win31_vdd_interval_idle(const PAL_Win31VddInterval *i)
{
    return pal_win31_vdd_interval_closed(i) && i->phase==PAL_INTERVAL_IDLE &&
        rg_video_producer_drained(i->transition->producer,i->transition->map->registry);
}
int pal_win31_vdd_interval_active(const PAL_Win31VddInterval *i)
{
    return associated(i) && i->phase==PAL_INTERVAL_ACTIVE && i->token &&
        i->aperture->state==PAL_VAP_OPEN && i->aperture->raw_may_be_mapped &&
        rg_video_producer_active(i->transition->producer,i->token);
}
int pal_win31_vdd_interval_bind(PAL_Win31VddInterval *i,PAL_Win31VddAperture *a,
      RG_VideoTransition *t,PAL_VddApertureGrantProof grant,
      PAL_VddIntervalEndProof complete,void *cookie)
{
    if(!i || i->phase!=PAL_INTERVAL_EMPTY || i->aperture || i->transition ||
       !a || !t || !grant || !complete) return 0;
    i->aperture=a; i->transition=t; i->grant=grant; i->complete=complete;
    i->cookie=cookie; i->phase=PAL_INTERVAL_IDLE;
    if(!pal_win31_vdd_interval_idle(i) || t->phase!=RG_TRANS_IDLE ||
       !rg_video_map_ready(t->map)) {
        i->aperture=0; i->transition=0; i->grant=0; i->complete=0;
        i->cookie=0; i->phase=PAL_INTERVAL_EMPTY;
        return 0;
    }
    return 1;
}
void pal_win31_vdd_interval_fault(PAL_Win31VddInterval *i)
{
    if(i && i->phase!=PAL_INTERVAL_EMPTY) {
        i->phase=PAL_INTERVAL_FAULT;
        rg_video_transition_fault(i->transition);
    }
}
/* One-way attempted containment only when no producer is admitted.
 * Native routines independently check scope and identity. If scope or
 * producer phase is lost, leave possible raw effects latched. This
 * does not make the failed interval reusable, even if containment
 * succeeds. No alteration of an uncertain outstanding token. */
static PAL_VddIntervalResult fail(PAL_Win31VddInterval *i,int contain)
{
    PAL_VddFenceReport report;
    if(contain && associated(i) && !i->token &&
       i->transition->producer->phase==RG_PRODUCER_DRAINED &&
       !i->transition->producer->active && i->aperture->raw_may_be_mapped) {
        if(i->aperture->state==PAL_VAP_FAULT)
            i->contain_result=pal_win31_vdd_aperture_contain(i->aperture,&report);
        else if(i->aperture->state==PAL_VAP_OPEN)
            i->contain_result=pal_win31_vdd_aperture_fence(i->aperture,&report);
    }
    pal_win31_vdd_interval_fault(i);
    return PAL_INTERVAL_FATAL;
}
PAL_VddIntervalResult pal_win31_vdd_interval_enter(PAL_Win31VddInterval *i,
                      unsigned long *token,unsigned short *selector)
{
    RG_VideoTransition *t;
    RG_VideoProducer *p;
    unsigned long value=0;
    if(!token || !selector || !i || i->phase==PAL_INTERVAL_EMPTY) return PAL_INTERVAL_BAD;
    if(pal_win31_vdd_interval_active(i)) return PAL_INTERVAL_BAD; /* no nesting */
    if(!pal_win31_vdd_interval_idle(i)) return fail(i,0);
    t=i->transition; p=t->producer;
    if(t->phase==RG_TRANS_DRAIN || t->phase==RG_TRANS_READY) return PAL_INTERVAL_DEFER;
    if(t->phase!=RG_TRANS_IDLE || !rg_video_map_ready(t->map)) return fail(i,0);
    if(!rg_video_map_physical(t->map,p->system)) return PAL_INTERVAL_DEFER;
    if(p->last_token>=0xffffffffUL) return fail(i,0);
    i->phase=PAL_INTERVAL_STARTING;
    i->aperture_result=pal_win31_vdd_aperture_open(i->aperture,i->grant,i->cookie,&i->audit);
    if(i->aperture_result==PAL_VAP_AUTHORITY && i->phase==PAL_INTERVAL_STARTING &&
       i->aperture->state==PAL_VAP_FENCED && !i->aperture->raw_may_be_mapped &&
       t->phase==RG_TRANS_IDLE && rg_video_producer_drained(p,t->map->registry)) {
        i->phase=PAL_INTERVAL_IDLE; return PAL_INTERVAL_DEFER;
    }
    if(i->aperture_result!=PAL_VAP_OK || i->phase!=PAL_INTERVAL_STARTING ||
       t->phase!=RG_TRANS_IDLE || !associated(i) ||
       i->aperture->state!=PAL_VAP_OPEN || !i->aperture->raw_may_be_mapped)
        return fail(i,1);
    if(!rg_video_producer_open(p,t->map) || !rg_video_producer_enter(p,&value))
        return fail(i,1);
    i->token=value; i->phase=PAL_INTERVAL_ACTIVE;
    if(!pal_win31_vdd_interval_active(i)) return fail(i,0);
    *token=value; *selector=(unsigned short)i->aperture->selector;
    return PAL_INTERVAL_OK;
}
PAL_VddIntervalResult pal_win31_vdd_interval_leave(PAL_Win31VddInterval *i,
                      unsigned long token)
{
    RG_VideoTransition *t;
    RG_VideoProducer *p;
    if(!i || i->phase==PAL_INTERVAL_EMPTY) return PAL_INTERVAL_BAD;
    if(i->phase==PAL_INTERVAL_IDLE && pal_win31_vdd_interval_idle(i)) return PAL_INTERVAL_BAD;
    if(!pal_win31_vdd_interval_active(i)) return fail(i,0);
    if(!token || token!=i->token) return PAL_INTERVAL_BAD;
    t=i->transition; p=t->producer;
    /* A queued voluntary focus change may already have drained admission.
     * It cannot execute until this exact operation is retired and fenced. */
    if(t->phase!=RG_TRANS_IDLE && t->phase!=RG_TRANS_DRAIN) return fail(i,0);
    if(!i->complete(i->cookie,p->system,token) || !pal_win31_vdd_interval_active(i))
        return fail(i,0); /* never release uncertain hardware work */
    i->phase=PAL_INTERVAL_ENDING;
    if(rg_video_producer_drain(p) || p->phase!=RG_PRODUCER_DRAINING ||
       !rg_video_producer_leave(p,token) || !rg_video_producer_drained(p,t->map->registry))
        return fail(i,0);
    i->token=0; /* exact completion proved, but raw mapping still possible */
    i->aperture_result=pal_win31_vdd_aperture_fence(i->aperture,&i->audit);
    if(i->aperture_result!=PAL_VAP_OK || i->phase!=PAL_INTERVAL_ENDING ||
       (t->phase!=RG_TRANS_IDLE && t->phase!=RG_TRANS_DRAIN))
        return fail(i,1);
    i->phase=PAL_INTERVAL_IDLE;
    if(!pal_win31_vdd_interval_idle(i)) return fail(i,0);
    return PAL_INTERVAL_OK;
}
