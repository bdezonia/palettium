/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_vm.h"
#include <stddef.h>
#include <limits.h>

#define VM_KEY_MAX 0xffffffffUL

static int key_valid(unsigned long h)
{
#if ULONG_MAX > 0xffffffffUL
    if(h>VM_KEY_MAX) return 0;
#endif
    return h!=0;
}

static int initialized(const RG_VideoVmRegistry *r)
{
    return r && r->owner && r->owner->phase>=RG_VIDEO_IDLE &&
           r->owner->phase<=RG_VIDEO_FAULT;
}
static RG_VideoResult can_change(const RG_VideoVmRegistry *r)
{
    if(!initialized(r)) return RG_VIDEO_INVALID;
    return r->owner->phase==RG_VIDEO_SWITCHING?RG_VIDEO_BUSY:RG_VIDEO_OK;
}
RG_VideoResult rg_video_vm_init(RG_VideoVmRegistry *r,RG_VideoOwner *o)
{
    if(!r || r->owner || !o || o->phase!=RG_VIDEO_IDLE || o->current)
        return RG_VIDEO_INVALID;
    r->owner=o; r->head=NULL; r->system=NULL; r->last_generation=0;
    return RG_VIDEO_OK;
}
static RG_VideoVm *find(const RG_VideoVmRegistry *r,unsigned long h)
{
    RG_VideoVm *p;
    if(!initialized(r) || !key_valid(h)) return NULL;
    for(p=r->head;p;p=p->next)
        if(p->ref.handle==h) return p;
    return NULL;
}
static RG_VideoVm *resolve(const RG_VideoVmRegistry *r,RG_VideoVmRef ref)
{
    RG_VideoVm *p=find(r,ref.handle);
    return p && ref.generation && p->ref.generation==ref.generation &&
           p->slot && p->slot->owner==r->owner?p:NULL;
}
const RG_VideoVm *rg_video_vm_find(const RG_VideoVmRegistry *r,unsigned long h)
{
    return find(r,h);
}
const RG_VideoVm *rg_video_vm_resolve(const RG_VideoVmRegistry *r,RG_VideoVmRef ref)
{
    return resolve(r,ref);
}
RG_VideoResult rg_video_vm_create(RG_VideoVmRegistry *r,RG_VideoVm *p,
                  RG_VideoContext *s,void *storage,unsigned long h,int system)
{
    RG_VideoVm *q;
    RG_VideoResult rc=can_change(r);
    if(rc!=RG_VIDEO_OK) return rc;
    if(!p || p->state!=RG_VM_EMPTY || !s || !storage || !key_valid(h) ||
       r->last_generation>=VM_KEY_MAX || find(r,h) ||
       (system? (r->head!=NULL || r->system!=NULL):
        (!r->system || r->system->state==RG_VM_STOPPED)))
        return RG_VIDEO_INVALID;
    for(q=r->head;q;q=q->next)
        if(q==p || q->slot==s || q->slot->storage==storage) return RG_VIDEO_INVALID;
    rc=rg_video_attach(r->owner,s,storage);
    if(rc!=RG_VIDEO_OK) return rc;
    p->ref.handle=h; p->ref.generation=++r->last_generation;
    p->slot=s; p->state=RG_VM_CREATING; p->next=r->head;
    r->head=p;
    if(system) r->system=p;
    return RG_VIDEO_OK;
}
RG_VideoResult rg_video_vm_publish(RG_VideoVmRegistry *r,RG_VideoVmRef ref,int valid)
{
    RG_VideoVm *p;
    RG_VideoResult rc=can_change(r);
    if(rc!=RG_VIDEO_OK) return rc;
    p=resolve(r,ref);
    if(!p || p->state==RG_VM_STOPPED) return RG_VIDEO_INVALID;
    return rg_video_set_saved(p->slot,valid);
}
static RG_VideoResult runnable(RG_VideoVmRegistry *r,RG_VideoVmRef ref,RG_VideoVmState from)
{
    RG_VideoVm *p;
    RG_VideoResult rc=can_change(r);
    if(rc!=RG_VIDEO_OK) return rc;
    p=resolve(r,ref);
    if(!p || p->state!=from) return RG_VIDEO_INVALID;
    if(!rg_video_can_virtual(p->slot)) return RG_VIDEO_NO_SNAPSHOT;
    p->state=RG_VM_RUNNABLE;
    return RG_VIDEO_OK;
}
RG_VideoResult rg_video_vm_ready(RG_VideoVmRegistry *r,RG_VideoVmRef ref)
{
    return runnable(r,ref,RG_VM_CREATING);
}
RG_VideoResult rg_video_vm_resume(RG_VideoVmRegistry *r,RG_VideoVmRef ref)
{
    return runnable(r,ref,RG_VM_SUSPENDED);
}
RG_VideoResult rg_video_vm_select(RG_VideoVmRegistry *r,const RG_VideoVmRef *ref)
{
    RG_VideoVm *p;
    RG_VideoResult rc=can_change(r);
    if(rc!=RG_VIDEO_OK) return rc;
    if(!ref) return rg_video_switch(r->owner,NULL);
    p=resolve(r,*ref);
    if(!p || p->state!=RG_VM_RUNNABLE) return RG_VIDEO_INVALID;
    return rg_video_switch(r->owner,p->slot);
}
static RG_VideoResult halt(RG_VideoVmRegistry *r,RG_VideoVmRef ref,int stop)
{
    RG_VideoVm *p;
    RG_VideoResult rc=can_change(r);
    if(rc!=RG_VIDEO_OK) return rc;
    p=resolve(r,ref);
    if(!p || (!stop && p->state!=RG_VM_RUNNABLE)) return RG_VIDEO_INVALID;
    p->state=stop?RG_VM_STOPPED:RG_VM_SUSPENDED;
    if(r->owner->current==p->slot) return rg_video_switch(r->owner,NULL);
    return RG_VIDEO_OK;
}
RG_VideoResult rg_video_vm_suspend(RG_VideoVmRegistry *r,RG_VideoVmRef ref)
{
    return halt(r,ref,0);
}
RG_VideoResult rg_video_vm_stop(RG_VideoVmRegistry *r,RG_VideoVmRef ref)
{
    return halt(r,ref,1);
}
RG_VideoResult rg_video_vm_destroy(RG_VideoVmRegistry *r,RG_VideoVmRef ref)
{
    RG_VideoVm *p,**link;
    RG_VideoResult rc=can_change(r);
    if(rc!=RG_VIDEO_OK) return rc;
    p=resolve(r,ref);
    if(!p || p->state!=RG_VM_STOPPED) return RG_VIDEO_INVALID;
    if(p==r->system && (r->head!=p || p->next)) return RG_VIDEO_BUSY;
    rc=rg_video_detach(p->slot);
    if(rc!=RG_VIDEO_OK) return rc;
    for(link=&r->head;*link!=p;link=&(*link)->next) {}
    *link=p->next;
    if(p==r->system) r->system=NULL;
    p->next=NULL; p->slot=NULL; p->state=RG_VM_EMPTY;
    p->ref.handle=0; p->ref.generation=0;
    return RG_VIDEO_OK;
}
RG_VideoContext *rg_video_vm_guest(const RG_VideoVmRegistry *r,RG_VideoVmRef ref)
{
    RG_VideoVm *p=resolve(r,ref);
    return p && p->state==RG_VM_RUNNABLE && rg_video_can_virtual(p->slot)?p->slot:NULL;
}
RG_VideoContext *rg_video_vm_physical(const RG_VideoVmRegistry *r,RG_VideoVmRef ref)
{
    RG_VideoVm *p=resolve(r,ref);
    return p && p->state==RG_VM_RUNNABLE && rg_video_can_physical(p->slot)?p->slot:NULL;
}
const RG_VideoContext *rg_video_vm_view(const RG_VideoVmRegistry *r,RG_VideoVmRef ref)
{
    RG_VideoVm *p=resolve(r,ref);
    return p && p->state!=RG_VM_CREATING && rg_video_can_virtual(p->slot)?p->slot:NULL;
}
