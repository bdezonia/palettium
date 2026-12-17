/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_producer.h"

static int bound(const RG_VideoProducer *p)
{
    return p && p->registry && p->registry->system &&
           rg_video_vm_resolve(p->registry,p->system)==p->registry->system;
}
static int owned(const RG_VideoProducer *p)
{
    return bound(p) && p->map && p->map->registry==p->registry &&
           rg_video_map_physical(p->map,p->system)!=0;
}
int rg_video_producer_bind(RG_VideoProducer *p,const RG_VideoVmRegistry *r)
{
    if(!p || p->phase!=RG_PRODUCER_EMPTY || p->registry || p->map ||
       p->active || p->last_token || !r || !r->system ||
       rg_video_vm_resolve(r,r->system->ref)!=r->system) return 0;
    p->registry=r; p->system=r->system->ref; p->phase=RG_PRODUCER_DRAINED;
    return 1;
}
int rg_video_producer_drained(const RG_VideoProducer *p,const RG_VideoVmRegistry *r)
{
    return bound(p) && p->registry==r && p->phase==RG_PRODUCER_DRAINED && !p->active;
}
int rg_video_producer_open(RG_VideoProducer *p,const RG_VideoMap *m)
{
    if(!p || !m || !rg_video_producer_drained(p,m->registry) ||
       !rg_video_map_physical(m,p->system)) return 0;
    if(p->last_token>=0xffffffffUL) {
        rg_video_producer_fault(p);
        return 0;
    }
    p->map=m; p->phase=RG_PRODUCER_OPEN;
    return 1;
}
int rg_video_producer_enter(RG_VideoProducer *p,unsigned long *token)
{
    if(!p || !token || p->phase!=RG_PRODUCER_OPEN || p->active)
        return 0;
    if(!owned(p) || p->last_token>=0xffffffffUL) {
        rg_video_producer_fault(p);
        return 0;
    }
    p->active=++p->last_token;
    *token=p->active;
    return 1;
}
int rg_video_producer_active(const RG_VideoProducer *p,unsigned long token)
{
    return p && token && p->active==token &&
           (p->phase==RG_PRODUCER_OPEN || p->phase==RG_PRODUCER_DRAINING) &&
           owned(p);
}
int rg_video_producer_drain(RG_VideoProducer *p)
{
    if(!bound(p) || p->phase==RG_PRODUCER_FAULT ||
       p->phase==RG_PRODUCER_EMPTY) return 0;
    if(p->phase==RG_PRODUCER_DRAINED) return !p->active;
    if(p->phase!=RG_PRODUCER_OPEN && p->phase!=RG_PRODUCER_DRAINING)
        return 0;
    if(p->active) {
        if(!owned(p)) rg_video_producer_fault(p);
        else p->phase=RG_PRODUCER_DRAINING;
        return 0;
    }
    p->phase=RG_PRODUCER_DRAINED;
    return 1;
}
int rg_video_producer_leave(RG_VideoProducer *p,unsigned long token)
{
    if(!p || !token || token!=p->active) return 0;
    if(!rg_video_producer_active(p,token)) {
        rg_video_producer_fault(p); /* keep uncertain outstanding lease */
        return 0;
    }
    p->active=0;
    if(p->phase==RG_PRODUCER_DRAINING) p->phase=RG_PRODUCER_DRAINED;
    return 1;
}
void rg_video_producer_fault(RG_VideoProducer *p)
{
    if(p) p->phase=RG_PRODUCER_FAULT;
}
