/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vm_observe.h"
#include <stddef.h>
#include <limits.h>

/* No actual backend in this observer. Unexpected invocation is a
 * diagnostic failure, never a successful hardware operation. */
static int reject(void *cookie,void *storage)
{
    PAL_Observe *o=cookie;
    (void)storage;
    ++o->unexpected_hardware;
    return 0;
}
static int reject_restore(void *cookie,const void *storage)
{
    return reject(cookie,(void *)storage);
}
static int refuse(PAL_Observe *o)
{
    ++o->refused;
    return 0;
}
static int miss(PAL_Observe *o)
{
    ++o->missed;
    return 0;
}
static PAL_ObserveSlot *find(PAL_Observe *o,unsigned long handle)
{
    const RG_VideoVm *p=rg_video_vm_find(&o->registry,handle);
    unsigned i;
    if(p) for(i=0;i<PAL_OBSERVE_SLOTS;++i)
        if(p==&o->slots[i].vm) return &o->slots[i];
    return NULL;
}
const PAL_ObserveSlot *pal_vm_observe_find(const PAL_Observe *o,unsigned long h)
{
    const RG_VideoVm *p;
    unsigned i;
    if(!o) return NULL;
    p=rg_video_vm_find(&o->registry,h);
    if(p) for(i=0;i<PAL_OBSERVE_SLOTS;++i)
        if(p==&o->slots[i].vm) return &o->slots[i];
    return NULL;
}
static int valid(unsigned long h)
{
#if ULONG_MAX > 0xffffffffUL
    if(h>0xffffffffUL) return 0;
#endif
    return h!=0;
}
static int attach(PAL_Observe *o,unsigned long h,int system)
{
    unsigned i;
    PAL_ObserveSlot *s;
    if(!valid(h)) return refuse(o);
    for(i=0;i<PAL_OBSERVE_SLOTS;++i)
        if(o->slots[i].stage==PAL_OBS_EMPTY) break;
    if(i==PAL_OBSERVE_SLOTS) return miss(o);
    s=&o->slots[i];
    if(rg_video_vm_create(&o->registry,&s->vm,&s->context,
                          &s->identity,h,system)!=RG_VIDEO_OK)
        return refuse(o);
    s->stage=PAL_OBS_ATTACHED;
    if(!system) ++o->created;
    return 1;
}
static int bootstrap(PAL_Observe *o,unsigned long h,unsigned long queried)
{
    RG_VideoOps ops;
    if(o->registry.owner || o->owner.phase!=RG_VIDEO_UNINITIALIZED ||
       !valid(h) || h!=queried) return refuse(o);
    ops.quiesce=reject; ops.capture=reject;
    ops.restore=reject_restore; ops.reset=NULL;
    if(rg_video_owner_init(&o->owner,&ops,o)!=RG_VIDEO_OK ||
       rg_video_vm_init(&o->registry,&o->owner)!=RG_VIDEO_OK)
        return refuse(o);
    return attach(o,h,1);
}
static int stop(PAL_Observe *o,PAL_ObserveSlot *s)
{
    if(s->stage==PAL_OBS_STOPPED) return 1;
    if(rg_video_vm_stop(&o->registry,s->vm.ref)!=RG_VIDEO_OK)
        return refuse(o);
    s->stage=PAL_OBS_STOPPED;
    s->suspended=0;
    if(&s->vm!=o->registry.system) ++o->stopped;
    return 1;
}
static int detach(PAL_Observe *o,PAL_ObserveSlot *s,int counted)
{
    /* No bindings, routes, deferred work or valid snapshots exist in the
     * observer. A production adapter must revoke them before destroy. */
    if(!stop(o,s)) return 0;
    if(rg_video_vm_destroy(&o->registry,s->vm.ref)!=RG_VIDEO_OK)
        return refuse(o);
    s->stage=PAL_OBS_EMPTY;
    if(counted) ++o->destroyed;
    return 1;
}
static int exit_observer(PAL_Observe *o)
{
    unsigned i;
    /* System_Exit / Sys_Critical_Exit are not VM-specific. This is
     * teardown of our observer, NOT evidence of guest Destroy_VM.
     * Don't invent guest stop/destroy notification counts here. */
    o->closing=1;
    for(i=0;i<PAL_OBSERVE_SLOTS;++i) {
        PAL_ObserveSlot *s=&o->slots[i];
        if(s->stage!=PAL_OBS_EMPTY && &s->vm!=o->registry.system) {
            if(rg_video_vm_stop(&o->registry,s->vm.ref)!=RG_VIDEO_OK ||
               rg_video_vm_destroy(&o->registry,s->vm.ref)!=RG_VIDEO_OK)
                return refuse(o);
            s->stage=PAL_OBS_EMPTY;
            s->suspended=0;
        }
    }
    if(o->registry.system) {
        for(i=0;i<PAL_OBSERVE_SLOTS;++i)
            if(&o->slots[i].vm==o->registry.system)
                if(!detach(o,&o->slots[i],0)) return 0;
    }
    o->exited=1;
    return 1;
}
int pal_vm_observe_control(PAL_Observe *o,unsigned long msg,
                           unsigned long h,unsigned long queried)
{
    PAL_ObserveSlot *s;
    int system;
    if(!o) return 0;
    if(msg<32) o->seen|=1UL<<msg;
    if(msg==PAL_VM_SYS_CRITICAL_INIT) return 1;
    if(msg==PAL_VM_SYSTEM_EXIT || msg==PAL_VM_SYS_CRITICAL_EXIT)
        return exit_observer(o);
    if(o->closing && msg==PAL_VM_DEVICE_INIT) return refuse(o);
    if(msg==PAL_VM_DEVICE_INIT) return bootstrap(o,h,queried);
    /* Unknown / focus notifications never change owner or registry. */
    if(msg>PAL_VM_SET_DEVICE_FOCUS || msg==PAL_VM_SET_DEVICE_FOCUS)
        return 1;
    if(msg==PAL_VM_INIT_COMPLETE) {
        if(!o->registry.system || o->init_complete || o->closing)
            return refuse(o);
        o->init_complete=1;
        return 1;
    }
    if(msg==PAL_VM_CREATE) {
        if(o->closing || !o->registry.system || !o->init_complete ||
           rg_video_vm_find(&o->registry,h)) return refuse(o);
        /* System's native init must precede guest creation; its video
         * image remains deliberately unpublished. */
        s=find(o,o->registry.system->ref.handle);
        if(!s || s->stage!=PAL_OBS_INITIALIZED) return refuse(o);
        return attach(o,h,0);
    }
    s=find(o,h);
    if(!s) return miss(o);
    system=&s->vm==o->registry.system;
    /* Direct conditions keep the small native adapter free of explicit
     * dispatch-table data and preserve the per-notification checks. */
    if(msg==PAL_VM_SYS_VM_INIT) {
        if(!system || !o->init_complete || o->closing ||
           s->stage!=PAL_OBS_ATTACHED) return refuse(o);
        s->stage=PAL_OBS_INITIALIZED;
        return 1;
    }
    if(msg==PAL_VM_CRITICAL_INIT) {
        if(system || o->closing || s->stage!=PAL_OBS_ATTACHED)
            return refuse(o);
        s->stage=PAL_OBS_CRITICAL;
        return 1;
    }
    if(msg==PAL_VM_INIT) {
        if(system || o->closing || s->stage!=PAL_OBS_CRITICAL)
            return refuse(o);
        s->stage=PAL_OBS_INITIALIZED;
        ++o->initialized;
        return 1;
    }
    if(msg==PAL_VM_SYS_VM_TERMINATE || msg==PAL_VM_TERMINATE) {
        if(system!=(msg==PAL_VM_SYS_VM_TERMINATE) ||
           s->stage!=PAL_OBS_INITIALIZED) return refuse(o);
        s->stage=PAL_OBS_TERMINATING;
        if(system) o->closing=1;
        else ++o->terminations;
        /* VM_Terminate can still execute real-mode code. Critical stop
         * on Not_Executable (or Destroy fallback), not here. */
        return 1;
    }
    if(msg==PAL_VM_NOT_EXECUTABLE)
        return system?refuse(o):stop(o,s);
    if(msg==PAL_VM_DESTROY)
        return system?refuse(o):detach(o,s,1);
    if(msg==PAL_VM_SUSPEND || msg==PAL_VM_RESUME) {
        /* Scheduling notices identify a known VM; they do not prove
         * the native initialization handshake or a video grant.
         * Count notifications, not unique scheduling transitions.
         * Record a hint even during creation/termination. A stopped VM
         * stays stopped, including its cleared hint; a late resume
         * can never make it executable or republish an image. The
         * query adapter separately records unusual phases/duplicates. */
        if(msg==PAL_VM_SUSPEND) ++o->suspends;
        else ++o->resumes;
        if(s->stage!=PAL_OBS_STOPPED)
            s->suspended=msg==PAL_VM_SUSPEND;
        return 1;
    }
    return 1;
}
