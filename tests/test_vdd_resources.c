/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include "pal_vdd_resources.h"
#include "et4k_resource_ports.h"

#define SYS 0x80710000UL
typedef struct Mock {
    PAL_Win31VddResources r;
    PAL_VgaResourcePorts plan;
    unsigned identities,queries,assigns,pages,ports,enable;
    unsigned deny_identity,deny_query,omit_query,deny_assign,drop_readback;
    unsigned deny_page,deny_port;
    unsigned long global,local;
} Mock;

static int identity(void *cookie,unsigned long sys,const PAL_VgaResourcePorts *p)
{
    Mock *m=cookie;
    assert(sys==(m->identities?SYS:0UL) && !pal_win31_vdd_registered(&m->r));
    assert(pal_vga_resource_ports_complete_base(p));
    return ++m->identities!=m->deny_identity;
}
static int query(void *cookie,unsigned long vm,unsigned long *b)
{
    unsigned i;
    Mock *m=cookie;
    assert(vm==0 || vm==SYS);
    assert(!pal_win31_vdd_registered(&m->r));
    ++m->queries;
    if(m->queries==m->deny_query) return 0;
    if(m->queries==m->omit_query) return 1; /* incomplete write */
    for(i=0;i<PAL_VDD_PAGE_WORDS;++i) b[i]=0;
    b[PAL_VDD_APERTURE_WORD]=vm?m->local:m->global;
    if(m->drop_readback && m->queries>=2) b[PAL_VDD_APERTURE_WORD]&=~(1UL<<31);
    return 1;
}
static int assign(void *cookie,unsigned page,unsigned count)
{
    Mock *m=cookie;
    assert(page==0xa0 && count==32 && m->queries==1 && !m->global);
    assert(!pal_win31_vdd_registered(&m->r) && !m->pages && !m->ports);
    ++m->assigns;
    if(m->deny_assign) return 0;
    m->global=m->local=0xffffffffUL;
    return 1;
}
static int page(void *cookie,unsigned p)
{
    Mock *m=cookie;
    assert(m->r.assigned && m->queries==4 && !m->ports && p==0xa0+m->pages);
    assert(!pal_win31_vdd_registered(&m->r));
    if(p==m->deny_page) return 0;
    ++m->pages;
    return 1;
}
static int port(void *cookie,unsigned p)
{
    Mock *m=cookie;
    assert(m->pages==32 && m->enable==m->ports && p==m->r.ports.port[m->ports]);
    assert(!pal_win31_vdd_registered(&m->r));
    if(p==m->deny_port) return 0;
    ++m->ports;
    return 1;
}
static void enable(void *cookie,unsigned p)
{
    Mock *m=cookie;
    assert(m->ports==m->enable+1 && p==m->r.ports.port[m->enable]);
    assert(!pal_win31_vdd_registered(&m->r));
    ++m->enable;
}
static const PAL_Win31VddResourceOps ops={identity,query,assign,page,port,enable};
static void reset(Mock *m,int et)
{
    memset(m,0,sizeof(*m));
    assert(et?pal_et4k_resource_ports(&m->plan):pal_vga_resource_ports_base(&m->plan));
}
static int reserve(Mock *m)
{
    return pal_win31_vdd_reserve(&m->r,&ops,m,&m->plan,PAL_VM_SYS_CRITICAL_INIT);
}
static int setup(Mock *m)
{
    return pal_win31_vdd_register(&m->r,SYS,PAL_VM_DEVICE_INIT);
}
static void reserved(Mock *m)
{
    assert(reserve(m));
    assert(m->r.phase==PAL_VDD_RES_RESERVED && m->r.assigned==1);
    assert(!pal_win31_vdd_registered(&m->r) && m->queries==2 && m->assigns==1 && !m->r.system);
    assert(!m->pages && !m->ports);
}
static void failed(Mock *m,PAL_VddResourceError err,unsigned detail)
{
    unsigned n=m->queries+m->identities+m->assigns+m->pages+m->ports+m->enable;
    assert(m->r.phase==PAL_VDD_RES_FAILED && m->r.error==err && m->r.detail==detail);
    assert(!pal_win31_vdd_registered(&m->r));
    assert(!reserve(m) && !setup(m)); /* no implicit retry after failure */
    assert(n==m->queries+m->identities+m->assigns+m->pages+m->ports+m->enable);
}
int main(void)
{
    Mock m;
    unsigned i,n;
    assert(PAL_VDD_DEVICE_ID==0x0a && PAL_VDD_CHECK_UPDATE_SOON==13 &&
           PAL_VDD_SERVICE_COUNT==14);
    reset(&m,0);
    assert(m.plan.count==20 && pal_vga_resource_ports_complete_base(&m.plan));
    assert(pal_vga_resource_ports_contains(&m.plan,0x3b4u) &&
           pal_vga_resource_ports_contains(&m.plan,0x3dau));
    assert(!pal_vga_resource_ports_contains(&m.plan,0x3bc) &&
           !pal_vga_resource_ports_contains(&m.plan,0x3bd) &&
           !pal_vga_resource_ports_contains(&m.plan,0x3be) &&
           !pal_vga_resource_ports_contains(&m.plan,0x3cd));
    assert(!pal_vga_resource_port_add(&m.plan,0x3dau));
#if UINT_MAX > 65535u
    assert(!pal_vga_resource_port_add(&m.plan,65536UL));
#endif
    reserved(&m);
    m.plan.count=0; /* originally captured plan immutable across phases */
    assert(setup(&m) && pal_win31_vdd_registered(&m.r));
    assert(m.r.installed==20 && m.r.global_attempts==20 && m.r.hooked==32);
    pal_win31_vdd_resources_close(&m.r);
    assert(!pal_win31_vdd_registered(&m.r) && !reserve(&m) && !setup(&m));
    reset(&m,1); assert(m.plan.count==24);
    assert(pal_vga_resource_ports_contains(&m.plan,0x3cdu) &&
           pal_vga_resource_ports_contains(&m.plan,0x3bfu) &&
           pal_vga_resource_ports_contains(&m.plan,0x3b8u) &&
           pal_vga_resource_ports_contains(&m.plan,0x3d8u));
    reserved(&m); assert(setup(&m) && pal_win31_vdd_registered(&m.r));
    assert(m.r.installed==24 && m.r.global_attempts==24);
    assert(!setup(&m)); failed(&m,PAL_VDD_RES_ERR_SEQUENCE,0);
    puts("PASS: reusable explicit VGA/ET4K port inventories and complete init phase reservation/registration; no LPT claim or inferred physical grant");
    reset(&m,0); m.plan.port[0]=m.plan.port[1]; assert(!reserve(&m));
    failed(&m,PAL_VDD_RES_ERR_INPUT,0); assert(!m.identities);
    reset(&m,0); --m.plan.count; assert(!reserve(&m));
    failed(&m,PAL_VDD_RES_ERR_INPUT,0);
    reset(&m,0); m.deny_identity=1; assert(!reserve(&m));
    failed(&m,PAL_VDD_RES_ERR_IDENTITY,0); assert(!m.queries);
    reset(&m,0); m.global=1UL; assert(!reserve(&m));
    failed(&m,PAL_VDD_RES_ERR_CONFLICT,0xa0); assert(!m.assigns);
    reset(&m,0); reserved(&m); m.local=0x7fffffffUL; assert(!setup(&m));
    failed(&m,PAL_VDD_RES_ERR_SYSTEM_CLAIM,0xbf); assert(!m.pages);
    {
        i=1;
        reset(&m,0); m.deny_query=i; assert(!reserve(&m));
        failed(&m,PAL_VDD_RES_ERR_QUERY,0); assert(!m.assigns);
        reset(&m,0); m.omit_query=i; assert(!reserve(&m));
        failed(&m,PAL_VDD_RES_ERR_CONFLICT,0xa0); assert(!m.assigns);
    }
    reset(&m,0); m.deny_assign=1; assert(!reserve(&m));
    failed(&m,PAL_VDD_RES_ERR_ASSIGN,0xa0); assert(!m.r.assigned);
    reset(&m,0); m.drop_readback=1; assert(!reserve(&m));
    failed(&m,PAL_VDD_RES_ERR_READBACK,0xbf); assert(m.r.assigned);
    reset(&m,0); m.omit_query=2; assert(!reserve(&m));
    failed(&m,PAL_VDD_RES_ERR_READBACK,0xa0); assert(m.r.assigned);
    reset(&m,0); reserved(&m); m.omit_query=3; assert(!setup(&m));
    failed(&m,PAL_VDD_RES_ERR_READBACK,0xa0); assert(!m.pages);
    reset(&m,0); reserved(&m); m.omit_query=4; assert(!setup(&m));
    failed(&m,PAL_VDD_RES_ERR_SYSTEM_CLAIM,0xa0); assert(!m.pages);
    reset(&m,0); reserved(&m); m.deny_query=4; assert(!setup(&m));
    failed(&m,PAL_VDD_RES_ERR_SYSTEM_CLAIM,0xa0); assert(!m.pages);
    reset(&m,0); reserved(&m); m.deny_identity=2; assert(!setup(&m));
    failed(&m,PAL_VDD_RES_ERR_IDENTITY,0); assert(!m.pages);
    reset(&m,0); reserved(&m); assert(!pal_win31_vdd_register(&m.r,0,PAL_VM_DEVICE_INIT));
    failed(&m,PAL_VDD_RES_ERR_SEQUENCE,0);
    puts("PASS: incumbent identity, local/global conflicts, partial query, failed assignment/readback and invalid phase abort before hook");
    for(i=0;i<32;++i) {
        reset(&m,0); reserved(&m); m.deny_page=0xa0+i; assert(!setup(&m));
        failed(&m,PAL_VDD_RES_ERR_PAGE_HOOK,0xa0+i);
        assert(m.r.hooked==i && m.r.assigned==1 && !m.r.installed && !m.enable);
    }
    for(i=0,n=24;i<n;++i) {
        reset(&m,1); reserved(&m); m.deny_port=m.plan.port[i]; assert(!setup(&m));
        failed(&m,PAL_VDD_RES_ERR_PORT_HOOK,m.deny_port);
        assert(m.r.hooked==32 && m.r.installed==i && m.r.global_attempts==i);
    }
    puts("PASS: every page/port hook failure preserves exact partial registration and permanently refuses subsequent registration");
    return 0;
}
