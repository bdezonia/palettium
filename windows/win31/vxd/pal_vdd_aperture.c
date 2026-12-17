/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_aperture.h"
#include <limits.h>

#ifdef __WATCOMC__
typedef char vap_dword[sizeof(unsigned long)==4?1:-1];
typedef char vap_desc[sizeof(PAL_VddDescriptor)==8?1:-1];
#endif
#define U32MAX 0xffffffffUL
#define PRESENT 0x8000UL
#define ACCESSED 0x100UL
#define DPL 0x6000UL

static int dword(unsigned long n)
{
#if ULONG_MAX > 0xffffffffUL
    return n<=U32MAX;
#else
    (void)n;
    return 1;
#endif
}
static int same_ref(RG_VideoVmRef a,RG_VideoVmRef b)
{
    return a.handle==b.handle && a.generation==b.generation;
}
static int live(const PAL_Win31VddAperture *a)
{
    return a->map && a->fence.registry && a->fence.scope &&
        a->fence.producer && a->fence.control &&
        a->fence.control->stage==PAL_VDD_START_SYSTEM &&
        pal_win31_vdd_native_registered(a->fence.control->native) &&
        a->map->registry==a->fence.registry &&
        a->fence.producer->registry==a->fence.registry &&
        (!a->fence.producer->map || a->fence.producer->map==a->map);
}
static PAL_VddApertureResult scope(const PAL_Win31VddAperture *a,
                                  unsigned long current)
{
    const RG_VideoVmRegistry *r=a->fence.registry;
    if(!live(a)) return PAL_VAP_INPUT;
    if(a->fence.producer->phase!=RG_PRODUCER_DRAINED ||
       a->fence.producer->active) return PAL_VAP_DEFER;
    if(!dword(current) || !current ||
       !a->fence.scope(a->fence.scope_cookie,current) ||
       pal_vdd_sched_reentry() || pal_vdd_sched_current()!=current)
        return PAL_VAP_SCOPE;
    if(!rg_video_producer_drained(a->fence.producer,r) || !r->system ||
       !rg_video_vm_find(r,current) ||
       r->system->ref.handle!=a->fence.control->native->system ||
       pal_vdd_os_system()!=r->system->ref.handle ||
       (a->system.handle && rg_video_vm_resolve(r,a->system)!=r->system))
        return PAL_VAP_IDENTITY;
    return PAL_VAP_OK;
}
static unsigned long base_for(unsigned long vm)
{
    unsigned long h=pal_vdd_os_high_linear(vm);
    if(h<0x100000UL || h>0xfff40000UL || (h&0xfffUL)) return 0;
    return h+0xa0000UL;
}
static int shape(const PAL_VddDescriptor *d,unsigned long base)
{
    unsigned long lo=(base<<16)&U32MAX;
    unsigned long hi=(base&0xff000000UL)|((base>>16)&0xffUL)|0x1200UL;
    return dword(d->low) && dword(d->high) &&
        d->low==(lo|0xffffUL) && (d->high&DPL) &&
        (d->high&~(DPL|ACCESSED))==hi;
}
static int selector_ok(const PAL_Win31VddAperture *a)
{
    return a->selector<=0xffffUL && (a->selector&4UL) &&
        (a->selector&0xfff8UL) && (a->selector&3UL)==((a->closed.high&DPL)>>13);
}
static PAL_VddApertureResult bound(const PAL_Win31VddAperture *a,
                                  unsigned long current)
{
    PAL_VddApertureResult rc=scope(a,current);
    if(rc!=PAL_VAP_OK) return rc;
    if(!a->system.handle || !same_ref(a->system,a->fence.registry->system->ref) ||
       !a->base || base_for(a->system.handle)!=a->base ||
       !shape(&a->closed,a->base) || !selector_ok(a)) return PAL_VAP_IDENTITY;
    return scope(a,current);
}
static int desc_matches(const PAL_Win31VddAperture *a,int present)
{
    PAL_VddDescriptor d;
    d.low=d.high=0;
    pal_vdd_os_get_aperture(a->system.handle,a->selector,&d);
    return d.low==a->closed.low &&
       (d.high&~ACCESSED)==((a->closed.high&~ACCESSED)|(present?PRESENT:0));
}
static int ptes(unsigned long vm,int present)
{
    unsigned i;
    unsigned long p[PAL_VDD_APERTURE_COUNT],want;
    for(i=0;i<PAL_VDD_APERTURE_COUNT;++i) p[i]=7UL;
    if(!pal_vdd_os_v86_ptes(vm,p)) return 0;
    for(i=0;i<16;++i) {
        want=((0xa0UL+i)<<12)|7UL;
        if(!dword(p[i]) ||
           (present ? (p[i]&0xfffff007UL)!=want : (p[i]&7UL)!=0)) return 0;
    }
    return 1;
}
static PAL_VddApertureResult fault(PAL_Win31VddAperture *a,PAL_VddApertureResult rc)
{
    a->state=PAL_VAP_FAULT;
    return rc;
}
PAL_VddApertureResult pal_win31_vdd_aperture_alloc(PAL_Win31VddAperture *a,
                           const PAL_Win31VddFence *f,const RG_VideoMap *map)
{
    PAL_VddApertureResult rc;
    unsigned long current,base;
    if(!a || a->state!=PAL_VAP_EMPTY || !f || !map) return PAL_VAP_INPUT;
    a->fence=*f; a->map=map;
    if(!live(a)) return PAL_VAP_INPUT;
    current=pal_vdd_sched_current();
    rc=scope(a,current);
    if(rc!=PAL_VAP_OK) return rc;
    if(current!=f->registry->system->ref.handle || !rg_video_map_ready(map))
        return PAL_VAP_IDENTITY;
    base=base_for(current);
    if(!base) return PAL_VAP_IDENTITY;
    /* Initial allocation occurs with the target window already denied. */
    if(scope(a,current)!=PAL_VAP_OK || !ptes(current,0) ||
       scope(a,current)!=PAL_VAP_OK || !ptes(0,0) ||
       scope(a,current)!=PAL_VAP_OK) return PAL_VAP_MAPPING;
    a->base=base;
    a->system=f->registry->system->ref;
    a->closed.low=a->closed.high=0;
    pal_vdd_os_build_aperture(base,&a->closed);
    if(scope(a,current)!=PAL_VAP_OK || !shape(&a->closed,base))
        return fault(a,PAL_VAP_DESCRIPTOR);
    a->closed.high&=~ACCESSED;
    a->selector=pal_vdd_os_alloc_aperture(current,&a->closed);
    if(!selector_ok(a)) return fault(a,PAL_VAP_ALLOC);
    if(bound(a,current)!=PAL_VAP_OK || !desc_matches(a,0) ||
       bound(a,current)!=PAL_VAP_OK) return fault(a,PAL_VAP_DESCRIPTOR);
    a->state=PAL_VAP_CLOSED;
    return PAL_VAP_OK;
}
PAL_VddApertureResult pal_win31_vdd_aperture_open(PAL_Win31VddAperture *a)
{
    unsigned long current;
    PAL_VddApertureResult rc;
    PAL_VddDescriptor d;
    if(!a || a->state!=PAL_VAP_FENCED) return PAL_VAP_INPUT;
    current=pal_vdd_sched_current();
    rc=bound(a,current);
    if(rc!=PAL_VAP_OK) return rc==PAL_VAP_DEFER?rc:fault(a,rc);
    if(current!=a->system.handle || !rg_video_map_physical(a->map,a->system))
        return PAL_VAP_IDENTITY;
    if(!desc_matches(a,0) || bound(a,current)!=PAL_VAP_OK)
        return fault(a,PAL_VAP_DESCRIPTOR);
    if(!ptes(current,1) || bound(a,current)!=PAL_VAP_OK ||
       !ptes(0,1) || bound(a,current)!=PAL_VAP_OK)
        return fault(a,PAL_VAP_MAPPING);
    d=a->closed; d.high|=PRESENT;
    if(!pal_vdd_os_set_aperture(current,a->selector,&d) ||
       bound(a,current)!=PAL_VAP_OK || !desc_matches(a,1) ||
       bound(a,current)!=PAL_VAP_OK) return fault(a,PAL_VAP_DESCRIPTOR);
    if(!ptes(current,1) || bound(a,current)!=PAL_VAP_OK ||
       !ptes(0,1) || bound(a,current)!=PAL_VAP_OK)
        return fault(a,PAL_VAP_MAPPING);
    a->state=PAL_VAP_OPEN;
    return PAL_VAP_OK;
}
PAL_VddApertureResult pal_win31_vdd_aperture_fence(PAL_Win31VddAperture *a,
                                                     PAL_VddFenceReport *r)
{
    unsigned long current;
    PAL_VddApertureResult rc;
    if(!r || !a || (a->state!=PAL_VAP_CLOSED && a->state!=PAL_VAP_FENCED &&
                    a->state!=PAL_VAP_OPEN)) return PAL_VAP_INPUT;
    r->result=PAL_VDD_FENCE_INPUT; /* V86 report valid only if called below */
    current=pal_vdd_sched_current();
    rc=bound(a,current);
    if(rc!=PAL_VAP_OK) return rc==PAL_VAP_DEFER?rc:fault(a,rc);
    if(!desc_matches(a,a->state==PAL_VAP_OPEN) || bound(a,current)!=PAL_VAP_OK)
        return fault(a,PAL_VAP_DESCRIPTOR);
    if(a->state==PAL_VAP_OPEN &&
       (!pal_vdd_os_set_aperture(a->system.handle,a->selector,&a->closed) ||
        bound(a,current)!=PAL_VAP_OK || !desc_matches(a,0) ||
        bound(a,current)!=PAL_VAP_OK)) return fault(a,PAL_VAP_DESCRIPTOR);
    if(pal_win31_vdd_fence_v86(&a->fence,r)!=PAL_VDD_FENCE_V86_CLOSED)
        return fault(a,PAL_VAP_V86);
    if(r->current!=current || bound(a,current)!=PAL_VAP_OK ||
       !desc_matches(a,0) || bound(a,current)!=PAL_VAP_OK)
        return fault(a,PAL_VAP_DESCRIPTOR);
    if(!ptes(a->system.handle,0) || bound(a,current)!=PAL_VAP_OK)
        return fault(a,PAL_VAP_MAPPING);
    a->state=PAL_VAP_FENCED;
    return PAL_VAP_OK;
}
