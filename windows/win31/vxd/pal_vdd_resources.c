/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_lab_trace.h"
#include "pal_vdd_resources.h"
#include <stddef.h>
#include <limits.h>

static int fail(PAL_Win31VddResources *r,PAL_VddResourceError e,unsigned detail)
{
    r->error=e; r->detail=detail; r->phase=PAL_VDD_RES_FAILED;
    return 0;
}
static int system_valid(unsigned long system)
{
#if ULONG_MAX > 0xffffffffUL
    if(system>0xffffffffUL) return 0;
#endif
    return system!=0;
}
static int ops_valid(const PAL_Win31VddResourceOps *s)
{
    return s && s->identity && s->query && s->assign && s->hook_page &&
           s->install_port && s->global_trap;
}
static int get_mask(PAL_Win31VddResources *r,unsigned long vm,unsigned long *mask,int expect_assigned)
{
    unsigned long b[PAL_VDD_PAGE_WORDS];
    unsigned i;
    /* Preflight defaults to occupied; readback defaults to free.
     * An incomplete write of the aperture word cannot pass either. */
    for(i=0;i<PAL_VDD_PAGE_WORDS;++i) b[i]=expect_assigned?0:0xffffffffUL;
    if(!r->ops->query(r->cookie,vm,b)) return 0;
#if ULONG_MAX > 0xffffffffUL
    for(i=0;i<PAL_VDD_PAGE_WORDS;++i) if(b[i]>0xffffffffUL) return 0;
#endif
    *mask=b[PAL_VDD_APERTURE_WORD];
    return 1;
}
static unsigned first_page(unsigned long bits)
{
    unsigned n;
    for(n=0;n<PAL_VDD_APERTURE_COUNT;++n)
        if(bits&(1UL<<n)) return PAL_VDD_APERTURE_FIRST+n;
    return 0;
}
int pal_win31_vdd_reserve(PAL_Win31VddResources *r,
        const PAL_Win31VddResourceOps *ops,void *cookie,
        const PAL_VgaResourcePorts *p,unsigned long control)
{
    unsigned i;
    unsigned long global=0;
    if(!r || r->phase==PAL_VDD_RES_FAILED || r->phase==PAL_VDD_RES_CLOSED) return 0;
    if(r->phase!=PAL_VDD_RES_EMPTY) return fail(r,PAL_VDD_RES_ERR_SEQUENCE,0);
    if(control!=PAL_VM_SYS_CRITICAL_INIT || r->system ||
       !ops_valid(ops) || !pal_vga_resource_ports_complete_base(p))
        return fail(r,PAL_VDD_RES_ERR_INPUT,0);
    /* Snapshot complete inventory; do not allow caller's mutable
     * configuration to alter the set between initialization phases. */
    r->ports.count=p->count;
    for(i=0;i<p->count;++i) r->ports.port[i]=p->port[i];
    r->ops=ops; r->cookie=cookie;
    r->phase=PAL_VDD_RES_RESERVING;
    /* Sys_Critical_Init precedes a usable system VM. The actual
     * native PALRET claim required global reservation at this phase. */
    PAL_TRACE(0x2au,0);
    if(!ops->identity(cookie,0,&r->ports)) return fail(r,PAL_VDD_RES_ERR_IDENTITY,0);
    PAL_TRACE(0x2bu,0);
    if(!get_mask(r,0,&global,0)) return fail(r,PAL_VDD_RES_ERR_QUERY,0);
    if(global) return fail(r,PAL_VDD_RES_ERR_CONFLICT,first_page(global));
    PAL_TRACE(0x2cu,0);
    if(!ops->assign(cookie,PAL_VDD_APERTURE_FIRST,PAL_VDD_APERTURE_COUNT))
        return fail(r,PAL_VDD_RES_ERR_ASSIGN,PAL_VDD_APERTURE_FIRST);
    PAL_TRACE(0x2du,0);
    r->assigned=1; /* no mapping inferred, no automatic deassign */
    if(!get_mask(r,0,&global,1) || global!=PAL_VDD_APERTURE_MASK)
        return fail(r,PAL_VDD_RES_ERR_READBACK,first_page((~global)&PAL_VDD_APERTURE_MASK));
    r->phase=PAL_VDD_RES_RESERVED;
    return 1;
}
int pal_win31_vdd_register(PAL_Win31VddResources *r,unsigned long system,unsigned long control)
{
    unsigned i,p;
    unsigned long global=0,local=0;
    if(!r || r->phase==PAL_VDD_RES_FAILED || r->phase==PAL_VDD_RES_CLOSED) return 0;
    if(r->phase!=PAL_VDD_RES_RESERVED || control!=PAL_VM_DEVICE_INIT ||
       !system_valid(system) || r->system || !r->assigned ||
       !ops_valid(r->ops) || !pal_vga_resource_ports_complete_base(&r->ports))
        return fail(r,PAL_VDD_RES_ERR_SEQUENCE,0);
    r->system=system;
    r->phase=PAL_VDD_RES_HOOKING;
    PAL_TRACE(0x2eu,0);
    if(!r->ops->identity(r->cookie,system,&r->ports))
        return fail(r,PAL_VDD_RES_ERR_IDENTITY,0);
    if(!get_mask(r,0,&global,1) || global!=PAL_VDD_APERTURE_MASK)
        return fail(r,PAL_VDD_RES_ERR_READBACK,first_page((~global)&PAL_VDD_APERTURE_MASK));
    /* Global claim must have propagated to the actual system VM
     * before installing any hook; no reassign attempt on mismatch. */
    PAL_TRACE(0x2fu,0);
    if(!get_mask(r,system,&local,1) || local!=PAL_VDD_APERTURE_MASK)
        return fail(r,PAL_VDD_RES_ERR_SYSTEM_CLAIM,first_page((~local)&PAL_VDD_APERTURE_MASK));
    for(i=0;i<PAL_VDD_APERTURE_COUNT;++i) {
        p=PAL_VDD_APERTURE_FIRST+i;
        PAL_TRACE(0x30u,p);
        if(!r->ops->hook_page(r->cookie,p))
            return fail(r,PAL_VDD_RES_ERR_PAGE_HOOK,p);
        ++r->hooked;
    }
    for(i=0;i<r->ports.count;++i) {
        p=r->ports.port[i];
        PAL_TRACE(0x31u,p);
        if(!r->ops->install_port(r->cookie,p))
            return fail(r,PAL_VDD_RES_ERR_PORT_HOOK,p);
        ++r->installed;
        r->ops->global_trap(r->cookie,p);
        ++r->global_attempts;
    }
    r->phase=PAL_VDD_RES_REGISTERED;
    return 1;
}
int pal_win31_vdd_registered(const PAL_Win31VddResources *r)
{
    return r && r->phase==PAL_VDD_RES_REGISTERED && r->error==PAL_VDD_RES_ERR_NONE &&
        r->assigned==1 && r->hooked==PAL_VDD_APERTURE_COUNT &&
        r->installed==r->ports.count && r->global_attempts==r->ports.count &&
        pal_vga_resource_ports_complete_base(&r->ports);
}
void pal_win31_vdd_resources_close(PAL_Win31VddResources *r)
{
    if(r) r->phase=PAL_VDD_RES_CLOSED;
}
