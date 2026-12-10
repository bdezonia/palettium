/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_vm.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct Machine {
    RG_VideoOwner owner;
    RG_VideoVmRegistry registry;
    RG_VideoVm entry[3];
    RG_VideoContext slot[3];
    unsigned saved[3],live,events,fail;
} Machine;
static Machine m;
static void no_grants(Machine *v)
{
    unsigned i;
    ++v->events;
    assert(v->owner.phase==RG_VIDEO_SWITCHING);
    for(i=0;i<3;++i) {
        RG_VideoVmRef ref=v->entry[i].ref;
        assert(!rg_video_vm_guest(&v->registry,ref));
        assert(!rg_video_vm_physical(&v->registry,ref));
        assert(!rg_video_vm_view(&v->registry,ref));
        assert(rg_video_vm_stop(&v->registry,ref)==RG_VIDEO_BUSY);
        assert(rg_video_vm_destroy(&v->registry,ref)==RG_VIDEO_BUSY);
    }
    assert(rg_video_vm_select(&v->registry,0)==RG_VIDEO_BUSY);
}
static int quiet(void *h,void *storage)
{
    Machine *v=h;
    assert(storage); no_grants(v); return v->fail!=1;
}
static int capture(void *h,void *storage)
{
    Machine *v=h;
    no_grants(v); *(unsigned *)storage=v->live;
    return v->fail!=2;
}
static int restore(void *h,const void *storage)
{
    Machine *v=h;
    no_grants(v); v->live=*(const unsigned *)storage;
    return v->fail!=3;
}
static int reset(void *h)
{
    Machine *v=h;
    no_grants(v); v->live=0; return v->fail!=4;
}
static const RG_VideoOps ops={quiet,capture,restore,reset};
static void setup(void)
{
    memset(&m,0,sizeof(m));
    assert(rg_video_owner_init(&m.owner,&ops,&m)==RG_VIDEO_OK);
    assert(rg_video_vm_init(&m.registry,&m.owner)==RG_VIDEO_OK);
}
static void create(unsigned i,unsigned long handle)
{
    assert(rg_video_vm_create(&m.registry,&m.entry[i],&m.slot[i],
                             &m.saved[i],handle,i==0)==RG_VIDEO_OK);
}
static void ready(unsigned i,unsigned value)
{
    m.saved[i]=value;
    assert(rg_video_vm_publish(&m.registry,m.entry[i].ref,1)==RG_VIDEO_OK);
    assert(rg_video_vm_ready(&m.registry,m.entry[i].ref)==RG_VIDEO_OK);
}
static void lifecycle(void)
{
    RG_VideoVmRef a,b,c,stale,bad;
    unsigned events;
    setup();
    assert(rg_video_vm_create(&m.registry,&m.entry[1],&m.slot[1],&m.saved[1],22,0)==RG_VIDEO_INVALID);
    create(0,11); a=m.entry[0].ref;
    assert(rg_video_vm_ready(&m.registry,a)==RG_VIDEO_NO_SNAPSHOT);
    assert(!rg_video_vm_guest(&m.registry,a) && !rg_video_vm_view(&m.registry,a));
    assert(rg_video_vm_select(&m.registry,&a)==RG_VIDEO_INVALID);
    assert(rg_video_vm_create(&m.registry,&m.entry[1],&m.slot[1],&m.saved[1],11,0)==RG_VIDEO_INVALID);
    assert(rg_video_vm_create(&m.registry,&m.entry[1],&m.slot[1],&m.saved[0],22,0)==RG_VIDEO_INVALID);
    assert(rg_video_vm_create(&m.registry,&m.entry[1],&m.slot[0],&m.saved[1],22,0)==RG_VIDEO_INVALID);
    assert(rg_video_vm_create(&m.registry,&m.entry[1],&m.slot[1],&m.saved[1],22,1)==RG_VIDEO_INVALID);
    ready(0,100); create(1,22); b=m.entry[1].ref; ready(1,200);
    create(2,33); c=m.entry[2].ref;
    assert(rg_video_vm_find(&m.registry,22)==&m.entry[1]);
    assert(rg_video_vm_resolve(&m.registry,b)==&m.entry[1]);
    bad=b; ++bad.generation;
    assert(!rg_video_vm_resolve(&m.registry,bad));
    assert(rg_video_vm_select(&m.registry,&a)==RG_VIDEO_OK && m.live==100);
    assert(rg_video_vm_guest(&m.registry,b)==&m.slot[1]);
    assert(!rg_video_vm_guest(&m.registry,a) && !rg_video_vm_view(&m.registry,a));
    assert(rg_video_vm_physical(&m.registry,a)==&m.slot[0]);
    events=m.events;
    assert(rg_video_vm_select(&m.registry,&a)==RG_VIDEO_OK && m.events==events);
    assert(rg_video_vm_select(&m.registry,&c)==RG_VIDEO_INVALID && m.events==events);
    assert(rg_video_vm_suspend(&m.registry,b)==RG_VIDEO_OK && m.events==events);
    assert(!rg_video_vm_guest(&m.registry,b) && rg_video_vm_view(&m.registry,b)==&m.slot[1]);
    assert(rg_video_vm_select(&m.registry,&b)==RG_VIDEO_INVALID);
    assert(rg_video_vm_resume(&m.registry,b)==RG_VIDEO_OK);
    m.live=123;
    assert(rg_video_vm_suspend(&m.registry,a)==RG_VIDEO_OK && m.saved[0]==123);
    assert(!m.owner.current && !rg_video_vm_physical(&m.registry,a));
    assert(!rg_video_vm_guest(&m.registry,a) && rg_video_vm_view(&m.registry,a));
    assert(rg_video_vm_resume(&m.registry,a)==RG_VIDEO_OK && !m.owner.current);
    assert(rg_video_vm_select(&m.registry,&b)==RG_VIDEO_OK && m.live==200);
    m.live=222;
    assert(rg_video_vm_stop(&m.registry,b)==RG_VIDEO_OK && m.saved[1]==222);
    assert(rg_video_vm_stop(&m.registry,b)==RG_VIDEO_OK);
    assert(!rg_video_vm_guest(&m.registry,b) && rg_video_vm_view(&m.registry,b));
    assert(rg_video_vm_resume(&m.registry,b)==RG_VIDEO_INVALID);
    assert(rg_video_vm_publish(&m.registry,b,1)==RG_VIDEO_INVALID);
    assert(rg_video_vm_select(&m.registry,&b)==RG_VIDEO_INVALID);
    stale=b;
    assert(rg_video_vm_destroy(&m.registry,b)==RG_VIDEO_OK);
    assert(!rg_video_vm_find(&m.registry,22) && !m.slot[1].owner);
    create(1,22); b=m.entry[1].ref; ready(1,300);
    assert(stale.handle==b.handle && stale.generation!=b.generation);
    assert(!rg_video_vm_guest(&m.registry,stale) && !rg_video_vm_view(&m.registry,stale));
    assert(rg_video_vm_stop(&m.registry,stale)==RG_VIDEO_INVALID);
    assert(rg_video_vm_destroy(&m.registry,b)==RG_VIDEO_INVALID);
    assert(rg_video_vm_stop(&m.registry,c)==RG_VIDEO_OK && !rg_video_vm_view(&m.registry,c));
    assert(rg_video_vm_destroy(&m.registry,c)==RG_VIDEO_OK);
    assert(rg_video_vm_stop(&m.registry,a)==RG_VIDEO_OK);
    assert(rg_video_vm_destroy(&m.registry,a)==RG_VIDEO_BUSY);
    assert(rg_video_vm_stop(&m.registry,b)==RG_VIDEO_OK);
    assert(rg_video_vm_destroy(&m.registry,b)==RG_VIDEO_OK);
    assert(rg_video_vm_destroy(&m.registry,a)==RG_VIDEO_OK && !m.registry.head);
    puts("PASS: VM lifecycle, separate system VM, suspension, stopped snapshot, duplicate and recycled handles, partial creation and teardown");
}
static void faults(void)
{
    RG_VideoVmRef a,b;
    unsigned f;
    for(f=1;f<=3;++f) {
        setup(); create(0,1); ready(0,100); a=m.entry[0].ref;
        create(1,2); ready(1,200); b=m.entry[1].ref;
        assert(rg_video_vm_select(&m.registry,&a)==RG_VIDEO_OK);
        m.fail=f;
        if(f==3) {
            assert(rg_video_vm_select(&m.registry,&b)==RG_VIDEO_RESTORE_FAILED);
            assert(rg_video_vm_view(&m.registry,a));
        } else {
            assert(rg_video_vm_suspend(&m.registry,a)==
                   (f==1?RG_VIDEO_QUIESCE_FAILED:RG_VIDEO_CAPTURE_FAILED));
            assert(m.entry[0].state==RG_VM_SUSPENDED && !rg_video_vm_view(&m.registry,a));
            assert(rg_video_vm_resume(&m.registry,a)==RG_VIDEO_NO_SNAPSHOT);
        }
        assert(m.owner.phase==RG_VIDEO_FAULT);
        assert(!rg_video_vm_physical(&m.registry,a) && !rg_video_vm_physical(&m.registry,b));
        assert(rg_video_vm_guest(&m.registry,b));
        assert(rg_video_vm_select(&m.registry,&b)==RG_VIDEO_FAULTED);
        m.fail=0;
        assert(rg_video_recover(&m.owner)==RG_VIDEO_OK);
        assert(rg_video_vm_select(&m.registry,&b)==RG_VIDEO_OK);
        m.fail=2;
        assert(rg_video_vm_stop(&m.registry,b)==RG_VIDEO_CAPTURE_FAILED);
        assert(m.entry[1].state==RG_VM_STOPPED && !rg_video_vm_view(&m.registry,b));
        assert(rg_video_vm_destroy(&m.registry,b)==RG_VIDEO_OK);
        assert(rg_video_vm_stop(&m.registry,a)==RG_VIDEO_OK);
        assert(rg_video_vm_destroy(&m.registry,a)==RG_VIDEO_OK);
    }
    puts("PASS: lifecycle fault containment, failed revoke never grants, no lost-image resurrection, recover and destroy even after capture fault");
}
static void exhausted(void)
{
    setup(); create(0,1); ready(0,100);
    m.registry.last_generation=0xfffffffeUL;
    create(1,2);
    assert(m.entry[1].ref.generation==0xffffffffUL);
    assert(rg_video_vm_create(&m.registry,&m.entry[2],&m.slot[2],&m.saved[2],3,0)==RG_VIDEO_INVALID);
    assert(!m.slot[2].owner && !m.entry[2].ref.generation);
    puts("PASS: VM reference generation exhaustion refuses reuse without wrap");
}
int main(void)
{
    lifecycle(); faults(); exhausted(); return 0;
}
