/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vm_observe.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>

static PAL_Observe obs;
static void invariant(void)
{
    unsigned i;
    const RG_VideoVm *p;
    assert(!obs.owner.current && !obs.unexpected_hardware);
    assert(obs.owner.phase==RG_VIDEO_IDLE ||
           obs.owner.phase==RG_VIDEO_UNINITIALIZED);
    for(i=0;i<PAL_OBSERVE_SLOTS;++i) {
        const PAL_ObserveSlot *s=&obs.slots[i];
        if(s->stage==PAL_OBS_EMPTY) {
            assert(s->vm.state==RG_VM_EMPTY && !s->context.owner);
        } else {
            assert(s->vm.slot==&s->context);
            assert(s->context.storage==&s->identity && !s->context.saved);
            assert(s->vm.state==(s->stage==PAL_OBS_STOPPED?
                               RG_VM_STOPPED:RG_VM_CREATING));
            assert(rg_video_vm_resolve(&obs.registry,s->vm.ref)==&s->vm);
            assert(!rg_video_vm_guest(&obs.registry,s->vm.ref));
            assert(!rg_video_vm_physical(&obs.registry,s->vm.ref));
            assert(!rg_video_vm_view(&obs.registry,s->vm.ref));
            assert(rg_video_vm_select(&obs.registry,&s->vm.ref)==RG_VIDEO_INVALID);
        }
    }
    for(p=obs.registry.head;p;p=p->next)
        assert(pal_vm_observe_find(&obs,p->ref.handle)!=NULL);
}
static void event(unsigned long msg,unsigned long h,unsigned long queried,int ok)
{
    assert(pal_vm_observe_control(&obs,msg,h,queried)==ok);
    invariant();
}
static void boot(void)
{
    memset(&obs,0,sizeof(obs));
    event(PAL_VM_SYS_CRITICAL_INIT,0,0,1);
    event(PAL_VM_DEVICE_INIT,0x1234,0x1234,1);
    event(PAL_VM_INIT_COMPLETE,0,0,1);
    event(PAL_VM_SYS_VM_INIT,0x1234,0,1);
}
static void guest(unsigned long h)
{
    event(PAL_VM_CREATE,h,0,1);
    event(PAL_VM_CRITICAL_INIT,h,0,1);
    event(PAL_VM_INIT,h,0,1);
}
static void native_prefix(void)
{
    boot();
    guest(0x2345);
    /* Replay the native PASS bitmap, not a claim to its exact ordering. */
    event(PAL_VM_RESUME,0x2345,0,1);
    event(PAL_VM_SET_DEVICE_FOCUS,0x2345,0,1);
    assert(obs.seen==0xc38fUL);
    assert(obs.created==1 && obs.initialized==1 && obs.resumes==1);
    assert(!obs.suspends && !obs.missed && !obs.refused);
    assert(pal_vm_observe_find(&obs,0x2345)->stage==PAL_OBS_INITIALIZED);
    puts("PASS: native v0232 lifecycle bitmap registers real identities without any video grant");
}
static void lifetimes(void)
{
    RG_VideoVmRef old,second,other;
    boot(); guest(20); guest(30);
    old=pal_vm_observe_find(&obs,20)->vm.ref;
    other=pal_vm_observe_find(&obs,30)->vm.ref;
    event(PAL_VM_SUSPEND,20,0,1);
    assert(pal_vm_observe_find(&obs,20)->suspended);
    event(PAL_VM_RESUME,20,0,1);
    event(PAL_VM_TERMINATE,20,0,1);
    assert(pal_vm_observe_find(&obs,20)->vm.state==RG_VM_CREATING);
    event(PAL_VM_NOT_EXECUTABLE,20,0,1);
    event(PAL_VM_NOT_EXECUTABLE,20,0,1); /* idempotent stop */
    assert(pal_vm_observe_find(&obs,20)->vm.state==RG_VM_STOPPED);
    event(PAL_VM_DESTROY,20,0,1);
    assert(!rg_video_vm_resolve(&obs.registry,old));
    assert(rg_video_vm_resolve(&obs.registry,other));
    guest(20);
    second=pal_vm_observe_find(&obs,20)->vm.ref;
    assert(second.generation>old.generation);
    assert(!rg_video_vm_resolve(&obs.registry,old));
    event(PAL_VM_NOT_EXECUTABLE,30,0,1); /* abnormal */
    event(PAL_VM_DESTROY,30,0,1);
    event(PAL_VM_DESTROY,20,0,1); /* missing earlier notification */
    assert(obs.created==3 && obs.initialized==3 &&
           obs.terminations==1 && obs.stopped==3 && obs.destroyed==3);
    assert(obs.suspends==1 && obs.resumes==1 && !obs.missed && !obs.refused);
    assert(obs.registry.head==obs.registry.system);
    puts("PASS: concurrent guests, delayed destruction, abnormal cleanup and handle reuse");
}
static void refusal(void)
{
    unsigned i;
    memset(&obs,0,sizeof(obs));
    event(PAL_VM_DEVICE_INIT,1,2,0);
    event(PAL_VM_DEVICE_INIT,0,0,0);
#if ULONG_MAX > 0xffffffffUL
    event(PAL_VM_DEVICE_INIT,0x100000000UL,0x100000000UL,0);
#endif
    event(PAL_VM_DEVICE_INIT,1,1,1);
    event(PAL_VM_CREATE,2,0,0);
    event(PAL_VM_INIT_COMPLETE,0,0,1);
    event(PAL_VM_SYS_VM_INIT,2,0,0);
    event(PAL_VM_SYS_VM_INIT,1,0,1);
    event(PAL_VM_CREATE,1,0,0);
    event(PAL_VM_CREATE,0,0,0);
    for(i=2;i<=PAL_OBSERVE_SLOTS;++i)
        event(PAL_VM_CREATE,i,0,1);
    assert(obs.created==PAL_OBSERVE_SLOTS-1);
    event(PAL_VM_CREATE,100,0,0);
    assert(!pal_vm_observe_find(&obs,100));
    event(PAL_VM_CRITICAL_INIT,100,0,0);
    event(PAL_VM_INIT,2,0,0);
    event(PAL_VM_CRITICAL_INIT,2,0,1);
    event(PAL_VM_CRITICAL_INIT,2,0,0);
    event(PAL_VM_NOT_EXECUTABLE,2,0,1);
    event(PAL_VM_DESTROY,2,0,1);
    event(PAL_VM_DESTROY,2,0,0);
    guest(100);
    assert(obs.created==PAL_OBSERVE_SLOTS && obs.destroyed==1);
    event(PAL_VM_DESTROY,1,0,0);
    event(PAL_VM_RESUME,100,0,1);
    event(PAL_VM_SUSPEND,100,0,1);
    event(PAL_VM_SUSPEND,100,0,1);
    event(PAL_VM_RESUME,100,0,1);
    assert(obs.missed==4 && obs.refused>=7);
    puts("PASS: invalid sequencing, partial create, capacity loss, no eviction or phantom handles");
}
static void scheduling(void)
{
    RG_VideoVmRef ref;
    const PAL_ObserveSlot *p;
    boot();
    event(PAL_VM_CREATE,55,0,1);
    ref=pal_vm_observe_find(&obs,55)->vm.ref;
    event(PAL_VM_SUSPEND,55,0,1);
    event(PAL_VM_CRITICAL_INIT,55,0,1);
    event(PAL_VM_RESUME,55,0,1);
    assert(pal_vm_observe_find(&obs,55)->stage==PAL_OBS_CRITICAL);
    event(PAL_VM_INIT,55,0,1);
    event(PAL_VM_SUSPEND,55,0,1);
    event(PAL_VM_SUSPEND,55,0,1);
    event(PAL_VM_RESUME,55,0,1);
    event(PAL_VM_TERMINATE,55,0,1);
    event(PAL_VM_SUSPEND,55,0,1);
    event(PAL_VM_NOT_EXECUTABLE,55,0,1);
    event(PAL_VM_RESUME,55,0,1);
    event(PAL_VM_SUSPEND,55,0,1);
    p=pal_vm_observe_find(&obs,55);
    assert(p->stage==PAL_OBS_STOPPED && !p->suspended &&
           p->vm.state==RG_VM_STOPPED);
    assert(rg_video_vm_resolve(&obs.registry,ref)==&p->vm);
    event(PAL_VM_DESTROY,55,0,1);
    event(PAL_VM_RESUME,55,0,0);
    assert(obs.missed==1 && !obs.refused &&
           obs.suspends==5 && obs.resumes==3);
    puts("PASS: scheduling evidence orthogonal to native init/stop and all video readiness");
}
static void shutdown(void)
{
    RG_VideoVmRef sys,g;
    boot(); guest(2);
    sys=obs.registry.system->ref;
    g=pal_vm_observe_find(&obs,2)->vm.ref;
    event(PAL_VM_SYS_VM_TERMINATE,sys.handle,0,1);
    event(PAL_VM_CREATE,3,0,0);
    event(PAL_VM_SYSTEM_EXIT,0,0,1);
    event(PAL_VM_SYS_CRITICAL_EXIT,0,0,1);
    assert(obs.exited && obs.closing && !obs.registry.head && !obs.registry.system);
    assert(!obs.destroyed && !obs.stopped);
    assert(!rg_video_vm_resolve(&obs.registry,sys) &&
           !rg_video_vm_resolve(&obs.registry,g));
    event(PAL_VM_DEVICE_INIT,1,1,0);
    boot(); guest(2);
    event(PAL_VM_SYS_CRITICAL_EXIT,0,0,1); /* abnormal exit */
    assert(obs.exited && !obs.registry.head);
    memset(&obs,0,sizeof(obs));
    event(PAL_VM_SYSTEM_EXIT,0,0,1); /* shutdown before Device_Init */
    assert(obs.exited);
    puts("PASS: normal and abnormal observer teardown, no invented Destroy_VM evidence");
}
int main(void)
{
    native_prefix(); lifetimes(); refusal(); scheduling(); shutdown();
    return 0;
}
