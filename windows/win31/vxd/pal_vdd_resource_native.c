/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_lab_trace.h"
#include "pal_vdd_resource_native.h"
#include <limits.h>

#ifdef __WATCOMC__
typedef char native_ulong_is_dword[sizeof(unsigned long)==4?1:-1];
typedef char native_uint_is_dword[sizeof(unsigned)==4?1:-1];
typedef char native_array_is_36[sizeof(unsigned long[PAL_VDD_PAGE_WORDS])==36?1:-1];
#endif

static int bad(PAL_Win31VddNative *n,PAL_VddNativeError e)
{
    if(n && n->error==PAL_VDD_NATIVE_NONE) {
        n->error=e;
        PAL_TRACE(0x20u+e,n->resources.error);
    }
    return 0;
}
static int live(const PAL_Win31VddNative *n)
{
    return n && !n->closed && n->error==PAL_VDD_NATIVE_NONE;
}
static int identity(void *cookie,unsigned long vm,const PAL_VgaResourcePorts *p)
{
    PAL_Win31VddNative *n=cookie;
    return live(n) && n->in_control && vm==n->system &&
        n->attest && n->attest(n->attest_cookie,vm,p);
}
static int query(void *cookie,unsigned long vm,unsigned long *p)
{
    PAL_Win31VddNative *n=cookie;
    return live(n) && n->in_control && p && (!vm || vm==n->system) &&
           pal_vdd_os_query(vm,p);
}
static int assign(void *cookie,unsigned page,unsigned count)
{
    PAL_Win31VddNative *n=cookie;
    return live(n) && n->in_control==1 && page==PAL_VDD_APERTURE_FIRST &&
           count==PAL_VDD_APERTURE_COUNT && pal_vdd_os_assign();
}
static int hook_page(void *cookie,unsigned page)
{
    PAL_Win31VddNative *n=cookie;
    return live(n) && n->in_control==2 && page>=PAL_VDD_APERTURE_FIRST &&
           page-PAL_VDD_APERTURE_FIRST<PAL_VDD_APERTURE_COUNT &&
           pal_vdd_os_hook_page(page);
}
static int install_port(void *cookie,unsigned port)
{
    PAL_Win31VddNative *n=cookie;
    return live(n) && n->in_control==2 &&
           pal_vga_resource_ports_contains(&n->resources.ports,port) &&
           pal_vdd_os_install_port(port);
}
static void enable_global(void *cookie,unsigned port)
{
    PAL_Win31VddNative *n=cookie;
    if(live(n) && n->in_control==2 &&
       n->resources.installed==n->resources.global_attempts+1 &&
       n->resources.installed<=n->resources.ports.count &&
       n->resources.ports.port[n->resources.installed-1]==port)
        pal_vdd_os_enable_global(port);
    else bad(n,PAL_VDD_NATIVE_SEQUENCE);
}
static const PAL_Win31VddResourceOps native_ops={
    identity,query,assign,hook_page,install_port,enable_global
};

static int check_system(PAL_Win31VddNative *n,unsigned long handle)
{
    unsigned long version,vm;
    if(!handle) return bad(n,PAL_VDD_NATIVE_SYSTEM);
#if ULONG_MAX > 0xffffffffUL
    if(handle>0xffffffffUL) return bad(n,PAL_VDD_NATIVE_SYSTEM);
#endif
    PAL_TRACE(0x26u,0);
    version=pal_vdd_os_version();
    if(version!=0x030aUL) return bad(n,PAL_VDD_NATIVE_VERSION);
    PAL_TRACE(0x27u,version);
    vm=pal_vdd_os_system();
    if(!vm || vm!=handle || (n->system && n->system!=vm))
        return bad(n,PAL_VDD_NATIVE_SYSTEM);
    n->version=version;
    n->system=vm;
    return 1;
}
int pal_win31_vdd_native_reserve(PAL_Win31VddNative *n,unsigned long control,
        unsigned long handle,const PAL_VgaResourcePorts *ports,
        PAL_VddNativeAttest attest,void *cookie)
{
    int ok;
    if(!live(n)) return 0;
    if(control!=PAL_VM_SYS_CRITICAL_INIT || n->in_control ||
       n->resources.phase!=PAL_VDD_RES_EMPTY || n->attest)
        return bad(n,PAL_VDD_NATIVE_SEQUENCE);
    if(!attest || !pal_vga_resource_ports_complete_base(ports))
        return bad(n,PAL_VDD_NATIVE_INPUT);
    /* EBX is not an established VM handle in Sys_Critical_Init.
     * The selected DDB/board attestation must not rely on it. */
    (void)handle;
    n->attest=attest; n->attest_cookie=cookie; n->in_control=1;
    PAL_TRACE(0x28u,0);
    ok=pal_win31_vdd_reserve(&n->resources,&native_ops,n,ports,control);
    n->in_control=0;
    if(!ok) return bad(n,PAL_VDD_NATIVE_POLICY);
    return live(n);
}
int pal_win31_vdd_native_register(PAL_Win31VddNative *n,unsigned long control,
                                  unsigned long handle)
{
    int ok;
    if(!live(n)) return 0;
    if(control!=PAL_VM_DEVICE_INIT || n->in_control ||
       n->resources.phase!=PAL_VDD_RES_RESERVED || !n->attest)
        return bad(n,PAL_VDD_NATIVE_SEQUENCE);
    if(!check_system(n,handle)) return 0;
    n->in_control=2;
    PAL_TRACE(0x29u,0);
    ok=pal_win31_vdd_register(&n->resources,n->system,control);
    n->in_control=0;
    if(!ok) return bad(n,PAL_VDD_NATIVE_POLICY);
    return live(n);
}
int pal_win31_vdd_native_registered(const PAL_Win31VddNative *n)
{
    return live(n) && !n->in_control && n->version==0x030aUL &&
           n->system && pal_win31_vdd_registered(&n->resources);
}
void pal_win31_vdd_native_close(PAL_Win31VddNative *n)
{
    if(!n) return;
    n->closed=1; n->in_control=0;
    pal_win31_vdd_resources_close(&n->resources);
}
