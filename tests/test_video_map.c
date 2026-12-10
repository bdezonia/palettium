/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_map.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

typedef struct Machine {
    RG_VideoOwner owner;
    RG_VideoVmRegistry registry;
    RG_VideoMap map;
    RG_VideoVm entry[2];
    RG_VideoContext slot[2];
    unsigned saved[2],live;
    int fail_fence,fail_arm,fail_owner;
    int stopped, fenced, armed;
    unsigned n;
    char events[64];
} Machine;
static Machine m;
static void event(Machine *v,char c)
{
    unsigned i;
    assert(v->stopped && !rg_video_map_ready(&v->map));
    assert(v->map.phase==RG_MAP_BUSY);
    assert(rg_video_map_select(&v->map,0)==RG_MAP_IN_PROGRESS);
    assert(rg_video_map_recover(&v->map)==RG_MAP_IN_PROGRESS);
    for(i=0;i<2;++i) {
        assert(!rg_video_map_guest(&v->map,v->entry[i].ref));
        assert(!rg_video_map_physical(&v->map,v->entry[i].ref));
    }
    assert(v->n+1<sizeof(v->events));
    v->events[v->n++]=c; v->events[v->n]=0;
}
static int fence(void *cookie)
{
    Machine *v=cookie;
    event(v,'F');
    v->armed=0; v->fenced=0;
    if(v->fail_fence) return 0;
    v->fenced=1; return 1;
}
static int arm(void *cookie,const RG_VideoVmRef *ref)
{
    Machine *v=cookie;
    event(v,'A'); assert(v->fenced);
    if(ref) assert(rg_video_vm_physical(&v->registry,*ref));
    else assert(!v->owner.current);
    if(v->fail_arm) { v->fenced=0; return 0; }
    v->armed=1; return 1;
}
static int quiet(void *cookie,void *storage)
{
    Machine *v=cookie;
    assert(storage && v->fenced && !v->armed);
    event(v,'Q'); return v->fail_owner!=1;
}
static int capture(void *cookie,void *storage)
{
    Machine *v=cookie;
    assert(v->fenced && !v->armed);
    event(v,'C'); *(unsigned *)storage=v->live; return v->fail_owner!=2;
}
static int restore(void *cookie,const void *storage)
{
    Machine *v=cookie;
    assert(v->fenced && !v->armed);
    event(v,'R'); v->live=*(const unsigned *)storage; return v->fail_owner!=3;
}
static int reset(void *cookie)
{
    Machine *v=cookie;
    assert(v->fenced && !v->armed);
    event(v,'X'); v->live=0; return v->fail_owner!=4;
}
static const RG_VideoOps owner_ops={quiet,capture,restore,reset};
static const RG_VideoMapOps map_ops={fence,arm};
static void expect(const char *s)
{
    assert(!strcmp(m.events,s)); m.n=0; m.events[0]=0;
}
static void setup(void)
{
    unsigned i;
    memset(&m,0,sizeof(m)); m.stopped=1;
    assert(rg_video_owner_init(&m.owner,&owner_ops,&m)==RG_VIDEO_OK);
    assert(rg_video_vm_init(&m.registry,&m.owner)==RG_VIDEO_OK);
    for(i=0;i<2;++i) {
        assert(rg_video_vm_create(&m.registry,&m.entry[i],&m.slot[i],&m.saved[i],
                                 i+10UL,i==0)==RG_VIDEO_OK);
        m.saved[i]=100+i;
        assert(rg_video_vm_publish(&m.registry,m.entry[i].ref,1)==RG_VIDEO_OK);
        assert(rg_video_vm_ready(&m.registry,m.entry[i].ref)==RG_VIDEO_OK);
    }
}
static void normal(void)
{
    RG_VideoVmRef a,b,bad;
    setup(); a=m.entry[0].ref; b=m.entry[1].ref;
    assert(rg_video_map_init(&m.map,&m.registry,&map_ops,&m)==RG_MAP_OK);
    expect("FA"); assert(rg_video_map_guest(&m.map,a));
    assert(rg_video_map_select(&m.map,&a)==RG_MAP_OK && m.live==100);
    expect("FRA"); assert(rg_video_map_physical(&m.map,a));
    assert(rg_video_map_select(&m.map,&a)==RG_MAP_OK); expect("");
    bad=b; ++bad.generation;
    assert(rg_video_map_select(&m.map,&bad)==RG_MAP_INVALID); expect("");
    m.live=110;
    assert(rg_video_map_select(&m.map,&b)==RG_MAP_OK && m.saved[0]==110);
    expect("FQCRA"); assert(rg_video_map_physical(&m.map,b));
    assert(rg_video_map_suspend(&m.map,a)==RG_MAP_OK);
    expect("FA"); assert(!rg_video_map_guest(&m.map,a) && rg_video_map_physical(&m.map,b));
    assert(rg_video_vm_resume(&m.registry,a)==RG_VIDEO_OK);
    assert(rg_video_map_stop(&m.map,b)==RG_MAP_OK);
    expect("FQCA"); assert(!m.owner.current && !rg_video_map_guest(&m.map,b));
    assert(rg_video_vm_view(&m.registry,b));
    assert(rg_video_map_select(&m.map,&a)==RG_MAP_OK && m.live==110); expect("FRA");
    assert(rg_video_map_select(&m.map,0)==RG_MAP_OK); expect("FQCA");
    puts("PASS: mapping fence precedes capture/restore, arm follows owner result, lifecycle gate and same-owner no-op");
}
static void faults(void)
{
    RG_VideoVmRef a,b;
    setup(); a=m.entry[0].ref; b=m.entry[1].ref;
    m.fail_fence=1;
    assert(rg_video_map_init(&m.map,&m.registry,&map_ops,&m)==RG_MAP_FENCE_FAILED);
    expect("F"); assert(!rg_video_map_guest(&m.map,a));
    m.fail_fence=0;
    assert(rg_video_map_recover(&m.map)==RG_MAP_OK); expect("FA");
    assert(rg_video_map_select(&m.map,&a)==RG_MAP_OK); expect("FRA");
    m.fail_fence=1;
    assert(rg_video_map_select(&m.map,&b)==RG_MAP_FENCE_FAILED); expect("F");
    assert(m.owner.current==&m.slot[0] && !rg_video_map_physical(&m.map,a));
    assert(!rg_video_map_guest(&m.map,b));
    assert(rg_video_map_select(&m.map,&a)==RG_MAP_FAULTED); expect("");
    m.fail_fence=0;
    assert(rg_video_map_recover(&m.map)==RG_MAP_OK); expect("FQCA");
    assert(!m.owner.current);
    m.fail_arm=1;
    assert(rg_video_map_select(&m.map,&a)==RG_MAP_ARM_FAILED); expect("FRAF");
    assert(m.owner.current==&m.slot[0] && !rg_video_map_ready(&m.map));
    assert(!rg_video_map_physical(&m.map,a));
    m.fail_arm=0;
    assert(rg_video_map_recover(&m.map)==RG_MAP_OK); expect("FQCA");
    assert(rg_video_map_select(&m.map,&a)==RG_MAP_OK); expect("FRA");
    m.fail_owner=2;
    assert(rg_video_map_stop(&m.map,a)==RG_MAP_OWNER_FAILED); expect("FQC");
    assert(m.map.last_owner_result==RG_VIDEO_CAPTURE_FAILED);
    assert(m.entry[0].state==RG_VM_STOPPED && !m.slot[0].saved);
    assert(!rg_video_map_guest(&m.map,b));
    m.fail_owner=4;
    assert(rg_video_map_recover(&m.map)==RG_MAP_OWNER_FAILED); expect("FX");
    assert(m.map.last_owner_result==RG_VIDEO_RESET_FAILED);
    m.fail_owner=0;
    assert(rg_video_map_recover(&m.map)==RG_MAP_OK); expect("FXA");
    assert(!rg_video_map_guest(&m.map,a) && rg_video_map_guest(&m.map,b));
    m.fail_owner=3;
    assert(rg_video_map_select(&m.map,&b)==RG_MAP_OWNER_FAILED); expect("FR");
    assert(!rg_video_map_guest(&m.map,b));
    m.fail_owner=0;
    assert(rg_video_map_recover(&m.map)==RG_MAP_OK); expect("FXA");
    assert(rg_video_map_guest(&m.map,b));
    assert(rg_video_map_select(&m.map,&b)==RG_MAP_OK); expect("FRA");
    m.fail_fence=1;
    assert(rg_video_map_stop(&m.map,b)==RG_MAP_FENCE_FAILED); expect("F");
    assert(m.entry[1].state==RG_VM_RUNNABLE && !rg_video_map_guest(&m.map,b));
    assert(m.map.pending_halt==2u);
    m.fail_fence=0;
    assert(rg_video_map_recover(&m.map)==RG_MAP_OK); expect("FQCA");
    assert(m.entry[1].state==RG_VM_STOPPED && !m.map.pending_halt);
    assert(!rg_video_map_guest(&m.map,b) && !m.owner.current);
    puts("PASS: mapping fence/arm/owner failure quarantine, explicit re-fence, pending stop, reset or release, no automatic grant");
}
int main(void)
{
    normal(); faults(); return 0;
}
