/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "pal_vdd_resource_native.h"
#include "et4k_resource_ports.h"
#define SYS 0x80710000UL
static PAL_Win31VddNative n;
static PAL_VgaResourcePorts plan,snapshot;
static unsigned long version,system,global;
static unsigned versions,systems,identities,queries,assigns,pages,ports,enables;
static unsigned deny_identity,deny_page,deny_port;
static unsigned calls(void)
{
    return versions+systems+identities+queries+assigns+pages+ports+enables;
}
static void reset(int et)
{
    memset(&n,0,sizeof(n));
    version=0x030aUL; system=SYS; global=0;
    versions=systems=identities=queries=assigns=pages=ports=enables=0;
    deny_identity=deny_page=deny_port=0;
    assert(et?pal_et4k_resource_ports(&plan):pal_vga_resource_ports_base(&plan));
    snapshot=plan;
}
unsigned long PAL_LIFE_CALL pal_vdd_os_version(void)
{
    assert(!n.in_control); ++versions; return version;
}
unsigned long PAL_LIFE_CALL pal_vdd_os_system(void)
{
    assert(!n.in_control); ++systems; return system;
}
int PAL_LIFE_CALL pal_vdd_os_query(unsigned long vm,unsigned long *b)
{
    unsigned i;
    assert(n.in_control==(queries<3?1u:2u));
    assert(vm==(queries==1?SYS:0));
    ++queries;
    for(i=0;i<PAL_VDD_PAGE_WORDS;++i) b[i]=0;
    b[PAL_VDD_APERTURE_WORD]=vm?0:global;
    return 1;
}
int PAL_LIFE_CALL pal_vdd_os_assign(void)
{
    assert(n.in_control==1 && queries==2 && assigns==0 && !global);
    ++assigns; global=PAL_VDD_APERTURE_MASK; return 1;
}
int PAL_LIFE_CALL pal_vdd_os_hook_page(unsigned page)
{
    assert(n.in_control==2 && queries==4 && page==0xa0+pages && !ports);
    if(page==deny_page) return 0;
    ++pages; return 1;
}
int PAL_LIFE_CALL pal_vdd_os_install_port(unsigned port)
{
    assert(n.in_control==2 && pages==32 && ports==enables);
    assert(ports<snapshot.count && port==snapshot.port[ports]);
    if(port==deny_port) return 0;
    ++ports; return 1;
}
void PAL_LIFE_CALL pal_vdd_os_enable_global(unsigned port)
{
    assert(n.in_control==2 && ports==enables+1);
    assert(port==snapshot.port[enables]); ++enables;
}
static int attest(void *cookie,unsigned long vm,const PAL_VgaResourcePorts *p)
{
    unsigned i;
    assert(cookie==&n && vm==SYS && n.in_control==identities+1);
    assert(!pal_win31_vdd_native_registered(&n) && p==&n.resources.ports);
    assert(p->count==snapshot.count);
    for(i=0;i<p->count;++i) assert(p->port[i]==snapshot.port[i]);
    return ++identities!=deny_identity;
}
static int reserve(void)
{
    return pal_win31_vdd_native_reserve(&n,PAL_VM_SYS_CRITICAL_INIT,SYS,&plan,attest,&n);
}
static int reg(void)
{
    return pal_win31_vdd_native_register(&n,PAL_VM_DEVICE_INIT,SYS);
}
static void no_retry(PAL_VddNativeError err)
{
    unsigned before=calls();
    assert(n.error==err && !n.in_control && !pal_win31_vdd_native_registered(&n));
    assert(!reserve() && !reg());
    pal_win31_vdd_native_close(&n);
    assert(!reserve() && !reg() && calls()==before);
}
int main(void)
{
    int et;
    for(et=0;et<2;++et) {
        reset(et); assert(reserve());
        assert(versions==1 && systems==1 && identities==1 && queries==3 && assigns==1);
        assert(!pages && !ports && !pal_win31_vdd_native_registered(&n));
        plan.count=0; /* retained immutable copy */
        assert(reg() && pal_win31_vdd_native_registered(&n));
        assert(versions==2 && systems==2 && identities==2 && queries==4 && assigns==1);
        assert(pages==32 && ports==snapshot.count && enables==ports);
        pal_win31_vdd_native_close(&n);
        assert(!pal_win31_vdd_native_registered(&n));
        assert(!reg() && !reserve());
    }
    puts("PASS: Win386 native adapter gates exact system, reservation, immutable VGA/ET4K hooks and global enables");
    reset(0); assert(!reg() && calls()==0); no_retry(PAL_VDD_NATIVE_SEQUENCE);
    reset(0); assert(!pal_win31_vdd_native_reserve(&n,PAL_VM_DEVICE_INIT,SYS,&plan,attest,&n));
    assert(calls()==0); no_retry(PAL_VDD_NATIVE_SEQUENCE);
    reset(0); assert(!pal_win31_vdd_native_reserve(&n,PAL_VM_SYS_CRITICAL_INIT,SYS,&plan,0,&n));
    assert(calls()==0); no_retry(PAL_VDD_NATIVE_INPUT);
    reset(0); version=0x0400; assert(!reserve() && versions==1 && calls()==1);
    no_retry(PAL_VDD_NATIVE_VERSION);
    reset(0); system=SYS+1; assert(!reserve() && versions==1 && systems==1 && calls()==2);
    no_retry(PAL_VDD_NATIVE_SYSTEM);
    reset(0); deny_identity=1; assert(!reserve() && !queries && !assigns);
    no_retry(PAL_VDD_NATIVE_POLICY);
    reset(0); assert(reserve()); version=0x0400; assert(!reg() && !pages && queries==3);
    no_retry(PAL_VDD_NATIVE_VERSION);
    reset(0); assert(reserve()); system=SYS+1; assert(!reg() && !pages && queries==3);
    no_retry(PAL_VDD_NATIVE_SYSTEM);
    reset(0); assert(reserve()); deny_identity=2; assert(!reg() && !pages && queries==3);
    no_retry(PAL_VDD_NATIVE_POLICY);
    puts("PASS: wrong lifecycle, VMM ABI, actual system handle, or attestation fail closed without registration");
    reset(1); assert(reserve()); deny_page=0xa5; assert(!reg());
    assert(n.resources.error==PAL_VDD_RES_ERR_PAGE_HOOK && n.resources.detail==0xa5 &&
           n.resources.assigned && n.resources.hooked==5 && !n.resources.installed);
    no_retry(PAL_VDD_NATIVE_POLICY);
    reset(1); assert(reserve()); deny_port=snapshot.port[3]; assert(!reg());
    assert(n.resources.error==PAL_VDD_RES_ERR_PORT_HOOK && n.resources.detail==deny_port &&
           n.resources.hooked==32 && n.resources.installed==3 && n.resources.global_attempts==3);
    no_retry(PAL_VDD_NATIVE_POLICY);
    reset(0); assert(reserve()); assert(!reserve()); no_retry(PAL_VDD_NATIVE_SEQUENCE);
    puts("PASS: partial registrations retain precise counts; errors and closed adapters never retry");
    return 0;
}
