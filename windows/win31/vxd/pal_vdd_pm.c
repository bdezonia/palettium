/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_lab_trace.h"
#include "pal_vdd_ingress.h"
#include "pal_vdd_pm.h"
#include <string.h>
#include <limits.h>

/* Common protected-mode CRS prefix through SS, not the V86-only
 * tail. Read all prefix dwords, including the opaque saved fields;
 * never use the opaque values as addresses or write them. */
#define PM_DWORDS 14u
#define PM_BYTES (PM_DWORDS*4u)
#define PM_IP 9u
#define PM_CS 10u
#define PM_FLAGS 11u
#define PM_SP 12u
#define PM_SS 13u
#define PM_VM 0x20000UL
#define PM_PTE_ID 0xfffff007UL
static const unsigned offsets[PAL_PM_GPRS]={7,4,6,5,1,0};
typedef struct PmWitness {
    unsigned long high,first,last;
} PmWitness;

PAL_VddPmContext pal_vdd_pm_context;

static int dword(unsigned long a)
{
#if ULONG_MAX > 0xffffffffUL
    return a<=0xffffffffUL;
#else
    (void)a;
    return 1;
#endif
}
static int live(PAL_VddPmContext *p,unsigned long vm,unsigned long frame)
{
    PAL_Win31VddRuntime *r=p->runtime;
    const PAL_Win31V86Io *io=r->config.client;
    return !p->failed && r->booted && !r->failed &&
        r->control->stage==PAL_VDD_START_SYSTEM && !r->control->busy &&
        !r->page->busy && !r->switcher->busy && r->bus.phase==PAL_VDD_BUS_IDLE &&
        !pal_vdd_sched_reentry() && vm==r->native.system &&
        pal_vdd_sched_current()==vm && io->current()==vm &&
        pal_win31_vdd_native_registered(&r->native) &&
        rg_video_map_ready(&r->map) &&
        rg_video_producer_drained(&r->producer,&r->registry) &&
        rg_video_map_physical(&r->map,r->system.entry.ref) &&
        p->config.scope(p->config.cookie,vm,frame);
}
static int witness(PAL_VddPmContext *p,unsigned long vm,unsigned long frame,PmWitness *w)
{
    const PAL_Win31V86Io *io=p->runtime->config.client;
    w->high=0;
    if(!vm || !dword(vm) || frame<0x100000UL ||
       frame>0xffffffffUL-PM_BYTES+1u || (frame&3UL) ||
       !live(p,vm,frame) || io->locate(vm,&w->high)!=frame ||
       w->high<0x100000UL || w->high>0xffefffffUL || (w->high&4095UL) ||
       !pal_win31_v86_pte(io,frame,&w->first) ||
       !pal_win31_v86_pte(io,frame+PM_BYTES-1u,&w->last) ||
       (w->first&3UL)!=3UL || (w->last&3UL)!=3UL) return 0;
    w->first&=PM_PTE_ID; w->last&=PM_PTE_ID;
    return 1;
}
static int stable(PAL_VddPmContext *p,unsigned long vm,unsigned long frame,
                  const PmWitness *w,const unsigned long *expected)
{
    PmWitness now;
    const PAL_Win31V86Io *io=p->runtime->config.client;
    unsigned i,j;
    unsigned long v;
    if(!witness(p,vm,frame,&now) || now.high!=w->high ||
       now.first!=w->first || now.last!=w->last) return 0;
    for(i=0;i<PM_DWORDS;++i) {
        v=0;
        for(j=0;j<4u;++j) v|=(unsigned long)io->read(frame+i*4u+j)<<(j*8u);
        if(v!=expected[i]) return 0;
    }
    return witness(p,vm,frame,&now) && now.high==w->high &&
           now.first==w->first && now.last==w->last;
}
int pal_win31_vdd_pm_bind(PAL_VddPmContext *p,PAL_Win31VddRuntime *r,
                         const PAL_VddPmConfig *c)
{
    if(!p || p->runtime || p->busy || p->failed || !r || !r->control ||
       !r->page || !r->switcher || !r->config.client ||
       !c || !c->scope || (!c->request && !r->config.system_only)) return 0;
    p->runtime=r; p->config=*c;
    return 1;
}
int pal_win31_vdd_pm_dispatch(PAL_VddPmContext *p,unsigned long vm,unsigned long frame)
{
    PmWitness w;
    PAL_VddPmRequest req;
    PAL_VddPmReply reply;
    unsigned long orig[PM_DWORDS],v;
    const PAL_Win31V86Io *io;
    unsigned i,j,k;
    if(!p || !p->runtime || p->failed) return 0;
    if(p->busy) { p->failed=1; return 0; }
    p->busy=1;
    io=p->runtime->config.client;
    if(!witness(p,vm,frame,&w)) goto fail;
    for(i=0;i<PM_DWORDS;++i) {
        orig[i]=0;
        for(j=0;j<4u;++j) orig[i]|=(unsigned long)io->read(frame+i*4u+j)<<(j*8u);
    }
    if((orig[PM_FLAGS]&PM_VM) || !(orig[PM_CS]&0xfffcUL) ||
       !stable(p,vm,frame,&w,orig)) goto fail;
    for(i=0;i<PAL_PM_GPRS;++i) req.gpr[i]=orig[offsets[i]];
    req.ip=orig[PM_IP]; req.cs=orig[PM_CS]&0xffffUL;
    req.flags=orig[PM_FLAGS]; req.sp=orig[PM_SP]; req.ss=orig[PM_SS]&0xffffUL;
    memset(&reply,0,sizeof(reply));
    if(!p->config.request || !p->config.request(p->config.cookie,&req,&reply)) {
#ifdef PAL_VDD_LAB_TRACE
        pal_vdd_lab_layout(0x65u,req.gpr[PAL_PM_EAX]&255u,
                           (req.gpr[PAL_PM_EAX]>>8)&255u);
        PAL_TRACE_FREEZE(2u);
#endif
        goto fail;
    }
    if((reply.mask&~0x7fu) || reply.carry>1u ||
       !stable(p,vm,frame,&w,orig)) goto fail;
    /* Validate every output before the first store. */
    for(i=0;i<PAL_PM_GPRS;++i)
        if((reply.mask&(1u<<i)) && !dword(reply.gpr[i])) goto fail;
    for(i=0;i<=PAL_PM_GPRS;++i) {
        if(!(reply.mask&(1u<<i))) continue;
        k=i==PAL_PM_GPRS?PM_FLAGS:offsets[i];
        v=i==PAL_PM_GPRS?(orig[k]&~1UL)|reply.carry:reply.gpr[i];
        if(v==orig[k]) continue;
        if(!stable(p,vm,frame,&w,orig)) goto fail;
        io->write32(frame+k*4u,v);
        orig[k]=v;
        if(!stable(p,vm,frame,&w,orig)) goto fail;
    }
    p->busy=0;
    return 1;
fail:
    /* No normal return or retry after even a possible partial publication. */
    p->failed=1; p->busy=0;
    return 0;
}
int PAL_LIFE_CALL pal_vdd_pm_dispatch_native(unsigned long vm,unsigned long frame)
{
    int ok;
    if(!pal_win31_vdd_ingress_enter(PAL_VDD_INGRESS_PM,vm,frame,0)) { PAL_TRACE(0x62u,0); PAL_TRACE_FREEZE(2u); return 0; }
    ok=pal_win31_vdd_pm_dispatch(&pal_vdd_pm_context,vm,frame);
    ok=pal_win31_vdd_ingress_leave(PAL_VDD_INGRESS_PM) && ok;
    if(!ok) { PAL_TRACE(0x62u,0); PAL_TRACE_FREEZE(2u); }
    return ok;
}
