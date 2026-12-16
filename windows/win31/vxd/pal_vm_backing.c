/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vm_backing.h"
#include <limits.h>
#include <stddef.h>

static int reject(void *cookie,void *storage)
{
    PAL_Win31Backing *b=cookie;
    (void)storage; ++b->unexpected_hardware; return 0;
}
static int reject_restore(void *cookie,const void *storage)
{
    return reject(cookie,(void *)storage);
}
static int valid_handle(unsigned long h)
{
#if ULONG_MAX > 0xffffffffUL
    if(h>0xffffffffUL) return 0;
#endif
    return h!=0;
}
static PAL_Win31BackingResult refused(PAL_Win31Backing *b,PAL_Win31BackingResult rc)
{
    ++b->refused; return rc;
}
static PAL_Win31BackingResult missing(PAL_Win31Backing *b)
{
    ++b->missed; return PAL_BACKING_MISSING;
}
static PAL_Win31BackingVm *find(const PAL_Win31Backing *b,unsigned long h)
{
    const RG_VideoVm *v;
    unsigned i;
    if(!b || !b->records) return NULL;
    v=rg_video_vm_find(&b->registry,h);
    if(v) for(i=0;i<b->count;++i)
        if(v==&b->records[i].storage.entry) return &b->records[i];
    return NULL;
}
const PAL_Win31BackingVm *pal_win31_backing_find(const PAL_Win31Backing *b,unsigned long h)
{
    return find(b,h);
}
int pal_win31_backing_init(PAL_Win31Backing *b,PAL_Win31BackingVm *records,
    unsigned count,const PAL_VgaContextIo *binding,const PAL_Win31PageServices *services)
{
    RG_VideoOps ops;
    unsigned i,j;
    if(!b || b->records || !records || !count || !binding ||
       !services || !services->allocate || !services->release) return 0;
    for(i=0;i<count;++i) {
        if(records[i].stage || records[i].storage.phase || records[i].pages.handle ||
           records[i].pages.lease || records[i].storage.slot.owner) return 0;
        for(j=0;j<i;++j)
            if(records[i].extra && records[i].extra==records[j].extra) return 0;
    }
    ops.quiesce=reject; ops.capture=reject; ops.restore=reject_restore; ops.reset=0;
    if(rg_video_owner_init(&b->owner,&ops,b)!=RG_VIDEO_OK ||
       rg_video_vm_init(&b->registry,&b->owner)!=RG_VIDEO_OK) return 0;
    b->records=records; b->count=count; b->binding=binding; b->services=*services;
    return 1;
}
/* A corrupt provider returning a second live lease handle is ambiguous:
 * do not risk freeing the same native allocation twice. */
static int unique_handles(const PAL_Win31Backing *b)
{
    unsigned i,j;
    for(i=0;i<b->count;++i)
        if(b->records[i].pages.handle)
            for(j=0;j<i;++j)
                if(b->records[i].pages.handle==b->records[j].pages.handle) return 0;
    return 1;
}
static int private_only(const PAL_Win31BackingVm *v)
{
    return !v->storage.slot.saved && !v->storage.image.valid &&
           !v->storage.guest.memory.slot &&
           (v->storage.entry.state==RG_VM_CREATING ||
            v->storage.entry.state==RG_VM_STOPPED);
}
static PAL_Win31BackingResult attach(PAL_Win31Backing *b,unsigned long h,int system)
{
    unsigned i;
    PAL_Win31BackingVm *v;
    RG_VideoStoreAllocator a;
    PAL_VgaVmStorageResult rc;
    if(!unique_handles(b)) return refused(b,PAL_BACKING_BUSY);
    if(!valid_handle(h) || rg_video_vm_find(&b->registry,h))
        return refused(b,PAL_BACKING_INVALID);
    for(i=0;i<b->count;++i) {
        v=&b->records[i];
        if(v->stage==PAL_OBS_EMPTY && v->storage.phase==PAL_VGA_VM_STORAGE_EMPTY &&
           !v->pages.handle && !v->pages.lease) break;
    }
    if(i==b->count) return refused(b,PAL_BACKING_NO_RECORD);
    if(!pal_win31_page_allocator(&v->pages,&b->services,&a))
        return refused(b,PAL_BACKING_INVALID);
    rc=pal_vga_vm_storage_create(&v->storage,&b->registry,b->binding,
                                 v->extra,&a,h,system);
    if(rc!=PAL_VGA_VM_STORAGE_OK) {
        if(rc==PAL_VGA_VM_STORAGE_RELEASE_PENDING) {
            /* Provider lease exists but no registry entry. */
            ++b->acquired; ++b->release_pending;
            return refused(b,PAL_BACKING_RELEASE_PENDING);
        }
        /* A successfully rolled-back acquisition is invisible here;
         * acquired/freed count attached leases or quarantined rollback.
         * Provider-level counts can be checked independently. */
        ++b->alloc_failed;
        return refused(b,PAL_BACKING_ALLOC_FAILED);
    }
    ++b->acquired; v->stage=PAL_OBS_ATTACHED;
    if(!system) ++b->created;
    return unique_handles(b)?PAL_BACKING_OK:refused(b,PAL_BACKING_BUSY);
}
static PAL_Win31BackingResult stop(PAL_Win31Backing *b,PAL_Win31BackingVm *v,int count)
{
    if(!unique_handles(b) || !private_only(v) || b->owner.current || b->owner.phase!=RG_VIDEO_IDLE)
        return refused(b,PAL_BACKING_BUSY);
    if(v->stage==PAL_OBS_STOPPED) return PAL_BACKING_OK;
    if(rg_video_vm_stop(&b->registry,v->storage.entry.ref)!=RG_VIDEO_OK)
        return refused(b,PAL_BACKING_BUSY);
    v->stage=PAL_OBS_STOPPED; v->suspended=0;
    if(count) ++b->stopped;
    return PAL_BACKING_OK;
}
static PAL_Win31BackingResult detach(PAL_Win31Backing *b,PAL_Win31BackingVm *v,int count)
{
    PAL_VgaVmStorageResult rc;
    PAL_Win31BackingResult r=stop(b,v,count);
    if(r!=PAL_BACKING_OK) return r;
    rc=pal_vga_vm_storage_destroy(&v->storage,v->storage.entry.ref);
    if(rc!=PAL_VGA_VM_STORAGE_OK && rc!=PAL_VGA_VM_STORAGE_RELEASE_PENDING)
        return refused(b,PAL_BACKING_BUSY);
    v->stage=PAL_OBS_EMPTY; v->suspended=0;
    if(count) ++b->destroyed; /* exact native generation detached */
    if(rc==PAL_VGA_VM_STORAGE_RELEASE_PENDING) {
        ++b->release_pending; return refused(b,PAL_BACKING_RELEASE_PENDING);
    }
    ++b->freed; return PAL_BACKING_OK;
}
PAL_Win31BackingResult pal_win31_backing_retry(PAL_Win31Backing *b)
{
    unsigned i;
    PAL_Win31BackingResult r=PAL_BACKING_OK;
    if(!b || !b->records || b->exited==2) return PAL_BACKING_INVALID;
    if(!unique_handles(b)) return PAL_BACKING_BUSY;
    for(i=0;i<b->count;++i) {
        PAL_Win31BackingVm *v=&b->records[i];
        if(v->storage.phase==PAL_VGA_VM_STORAGE_PENDING) {
            if(pal_vga_vm_storage_retry(&v->storage)==PAL_VGA_VM_STORAGE_OK) {
                ++b->freed; --b->release_pending;
            } else r=PAL_BACKING_RELEASE_PENDING;
        }
    }
    return r;
}
static PAL_Win31BackingResult shutdown(PAL_Win31Backing *b)
{
    unsigned i;
    PAL_Win31BackingResult r=PAL_BACKING_OK,rc;
    b->closing=1;
    /* Retry older detached leases once, then retire registered guests
     * before the system. Never use native identity after detach. */
    if(pal_win31_backing_retry(b)!=PAL_BACKING_OK) r=PAL_BACKING_RELEASE_PENDING;
    for(i=0;i<b->count;++i) {
        PAL_Win31BackingVm *v=&b->records[i];
        if(v->storage.phase==PAL_VGA_VM_STORAGE_ATTACHED &&
           &v->storage.entry!=b->registry.system) {
            rc=detach(b,v,0);
            if(rc!=PAL_BACKING_OK) r=rc;
        }
    }
    if(b->registry.system) {
        PAL_Win31BackingVm *v=find(b,b->registry.system->ref.handle);
        rc=v?detach(b,v,0):PAL_BACKING_INVALID;
        if(rc!=PAL_BACKING_OK) r=rc;
    }
    b->exited=1; return r;
}
PAL_Win31BackingResult pal_win31_backing_control(PAL_Win31Backing *b,
    unsigned long msg,unsigned long h,unsigned long queried)
{
    PAL_Win31BackingVm *v;
    int system;
    PAL_Win31BackingResult rc;
    if(!b || !b->records) return PAL_BACKING_INVALID;
    if(msg==PAL_VM_SYS_CRITICAL_INIT) return PAL_BACKING_OK;
    if(msg==PAL_VM_SYS_CRITICAL_EXIT) {
        /* No memory manager service calls with interrupts disabled. */
        b->closing=1; b->exited=2;
        return b->registry.head || b->release_pending?PAL_BACKING_BUSY:PAL_BACKING_OK;
    }
    if(b->exited) return PAL_BACKING_INVALID;
    if(msg==PAL_VM_SYSTEM_EXIT) return shutdown(b);
    if(msg==PAL_VM_DEVICE_INIT) {
        if(b->system_handle || b->closing || !valid_handle(h) || h!=queried)
            return refused(b,PAL_BACKING_INVALID);
        b->system_handle=h; return PAL_BACKING_OK;
    }
    if(msg==PAL_VM_INIT_COMPLETE) {
        if(!b->system_handle || b->init_complete || b->closing)
            return refused(b,PAL_BACKING_INVALID);
        /* First actual system allocation at the native-qualified point. */
        b->init_complete=1;
        rc=attach(b,b->system_handle,1);
        return rc;
    }
    if(msg==PAL_VM_SET_DEVICE_FOCUS || msg>PAL_VM_SET_DEVICE_FOCUS)
        return PAL_BACKING_OK;
    if(msg==PAL_VM_CREATE) {
        v=find(b,b->system_handle);
        if(b->closing || !b->init_complete || !v ||
           v->stage!=PAL_OBS_INITIALIZED)
            return refused(b,PAL_BACKING_INVALID);
        return attach(b,h,0);
    }
    /* The system identity is known at Device_Init, but its allocation
     * deliberately waits for Init_Complete. Early scheduling hints
     * for that identity do not imply readiness or require backing. */
    if(!b->init_complete && b->system_handle && h==b->system_handle &&
       (msg==PAL_VM_SUSPEND || msg==PAL_VM_RESUME)) return PAL_BACKING_OK;
    v=find(b,h);
    if(!v) return missing(b);
    system=&v->storage.entry==b->registry.system;
    if(!private_only(v)) return refused(b,PAL_BACKING_BUSY);
    if(msg==PAL_VM_SYS_VM_INIT) {
        if(!system || b->closing || v->stage!=PAL_OBS_ATTACHED)
            return refused(b,PAL_BACKING_INVALID);
        v->stage=PAL_OBS_INITIALIZED; return PAL_BACKING_OK;
    }
    if(msg==PAL_VM_CRITICAL_INIT) {
        if(system || b->closing || v->stage!=PAL_OBS_ATTACHED)
            return refused(b,PAL_BACKING_INVALID);
        v->stage=PAL_OBS_CRITICAL; return PAL_BACKING_OK;
    }
    if(msg==PAL_VM_INIT) {
        if(system || b->closing || v->stage!=PAL_OBS_CRITICAL)
            return refused(b,PAL_BACKING_INVALID);
        v->stage=PAL_OBS_INITIALIZED; ++b->initialized; return PAL_BACKING_OK;
    }
    if(msg==PAL_VM_SYS_VM_TERMINATE || msg==PAL_VM_TERMINATE) {
        if(system!=(msg==PAL_VM_SYS_VM_TERMINATE) || v->stage!=PAL_OBS_INITIALIZED)
            return refused(b,PAL_BACKING_INVALID);
        v->stage=PAL_OBS_TERMINATING;
        if(system) b->closing=1; else ++b->terminations;
        return PAL_BACKING_OK;
    }
    if(msg==PAL_VM_NOT_EXECUTABLE)
        return system?refused(b,PAL_BACKING_INVALID):stop(b,v,1);
    if(msg==PAL_VM_DESTROY)
        return system?refused(b,PAL_BACKING_INVALID):detach(b,v,1);
    if(msg==PAL_VM_SUSPEND || msg==PAL_VM_RESUME) {
        if(v->stage!=PAL_OBS_STOPPED) v->suspended=msg==PAL_VM_SUSPEND;
    }
    return PAL_BACKING_OK;
}
int pal_win31_backing_invariant(const PAL_Win31Backing *b)
{
    unsigned i,attached=0,pending=0,actual=0;
    const RG_VideoVm *p;
    if(!b || !b->records || b->owner.phase!=RG_VIDEO_IDLE ||
       b->owner.current || b->unexpected_hardware || b->registry.owner!=&b->owner ||
       !unique_handles(b))
        return 0;
    for(i=0;i<b->count;++i) {
        const PAL_Win31BackingVm *v=&b->records[i];
        const PAL_VgaVmStorage *s=&v->storage;
        if(s->phase==PAL_VGA_VM_STORAGE_ATTACHED) {
            ++attached;
            if(!v->stage || !private_only(v) || !v->pages.handle || !v->pages.linear ||
               v->pages.lease!=&s->store || s->store.cookie!=&v->pages ||
               s->store.capacity!=b->binding->capacity || s->registry!=&b->registry ||
               s->entry.slot!=&s->slot || s->slot.storage!=&s->image ||
               s->image.store!=&s->store || s->image.binding!=b->binding ||
               rg_video_vm_resolve(&b->registry,s->entry.ref)!=&s->entry ||
               (v->stage==PAL_OBS_STOPPED)!=(s->entry.state==RG_VM_STOPPED))
                return 0;
        } else if(s->phase==PAL_VGA_VM_STORAGE_PENDING) {
            ++pending;
            if(v->stage || s->slot.owner || s->entry.state!=RG_VM_EMPTY ||
               !v->pages.handle || v->pages.lease!=&s->store) return 0;
        } else if(s->phase!=PAL_VGA_VM_STORAGE_EMPTY ||
                  v->stage || v->pages.handle || v->pages.lease) return 0;
    }
    for(p=b->registry.head;p;p=p->next) {
        if(++actual>b->count) return 0;
    }
    return actual==attached && pending==b->release_pending &&
           b->acquired>=b->freed && b->acquired-b->freed==attached+pending;
}
