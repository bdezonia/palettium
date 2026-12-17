/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_pm.h"
#include <stddef.h>
#include <limits.h>
#ifdef __WATCOMC__
typedef char pm_frame_size[sizeof(PAL_VddPmFrame)==32?1:-1];
typedef char pm_frame_offsets[(offsetof(PAL_VddPmFrame,edi)==0 &&
    offsetof(PAL_VddPmFrame,esi)==4 && offsetof(PAL_VddPmFrame,ebx)==16 &&
    offsetof(PAL_VddPmFrame,edx)==20 && offsetof(PAL_VddPmFrame,ecx)==24 &&
    offsetof(PAL_VddPmFrame,eax)==28)?1:-1];
typedef char pm_words_size[sizeof(PAL_PmWords)==12?1:-1];
#endif
static unsigned low(unsigned long v) { return (unsigned)(v&0xffffUL); }
static void put(unsigned long *v,unsigned w)
{
    *v=(*v&~0xffffUL)|(unsigned long)(w&0xffffu);
}
static int reply(PAL_VddPmFrame *f,unsigned status,unsigned long token,unsigned short selector)
{
    put(&f->eax,PAL_PM_REPLY); put(&f->ebx,PAL_PM_TAG);
    put(&f->ecx,selector?selector:PAL_PM_VERSION); put(&f->edx,status);
    put(&f->esi,low(token)); put(&f->edi,low(token>>16));
    return 1;
}
static int qualified(const PAL_Win31VddPmContext *c,unsigned long vm,
                     const PAL_VddPmFrame *f)
{
    const RG_VideoVmRegistry *r;
    if(!c || !c->proof || !vm || !c->proof(c->proof_cookie,vm,f))
        return 0;
#if ULONG_MAX > 0xffffffffUL
    if(vm>0xffffffffUL) return 0;
#endif
    if(!c->control || c->control->stage!=PAL_VDD_START_SYSTEM ||
       !pal_win31_vdd_native_registered(c->control->native) ||
       c->control->native->system!=vm || pal_vdd_sched_current()!=vm ||
       pal_vdd_os_system()!=vm || !c->map || !c->producer)
        return 0;
    if(!c->interval || !c->interval->transition || !c->interval->aperture ||
       c->interval->transition->map!=c->map || c->interval->transition->producer!=c->producer ||
       c->interval->aperture->fence.control!=c->control) return 0;
    if(c->switcher && (c->switcher->interval!=c->interval ||
       c->switcher->control!=c->control ||
       !c->switcher->transition || c->switcher->transition->map!=c->map ||
       c->switcher->transition->producer!=c->producer)) return 0;
    r=c->map->registry;
    return r && r->system && c->producer->registry==r &&
           r->system->ref.handle==vm &&
           rg_video_vm_resolve(r,c->producer->system)==r->system &&
           (!c->producer->map || c->producer->map==c->map);
}
int pal_win31_vdd_pm_reply(const PAL_Win31VddPmContext *c,unsigned long vm,
                           PAL_VddPmFrame *f)
{
    unsigned cmd;
    unsigned long token;
    unsigned short selector=0;
    PAL_VddIntervalResult rc;
    PAL_Win31VddInterval *i;
    if(!f || low(f->eax)!=PAL_PM_REQUEST || low(f->ebx)!=PAL_PM_TAG)
        return 0;
    if(!qualified(c,vm,f)) return reply(f,PAL_PM_DENIED,0,0);
    cmd=low(f->edx);
    token=(unsigned long)low(f->esi)|((unsigned long)low(f->edi)<<16);
    if(low(f->ecx)!=PAL_PM_VERSION ||
       (cmd!=PAL_PM_HELLO && cmd!=PAL_PM_ENTER && cmd!=PAL_PM_LEAVE) ||
       ((cmd==PAL_PM_LEAVE)!=(token!=0)))
        return reply(f,PAL_PM_BAD,0,0);
    i=c->interval;
    if(c->switcher && (c->switcher->failed || c->switcher->closed || c->switcher->busy)) {
        pal_win31_vdd_interval_fault(i); return 2;
    }
    if(i->phase==PAL_INTERVAL_FAULT || i->phase==PAL_INTERVAL_EMPTY)
        return 2; /* never normal return from a terminal route */
    if(cmd==PAL_PM_HELLO) {
        if(pal_win31_vdd_interval_active(i)) return reply(f,PAL_PM_BUSY,0,0);
        if(!pal_win31_vdd_interval_idle(i)) {
            pal_win31_vdd_interval_fault(i); return 2;
        }
        return reply(f,PAL_PM_OK,0,0);
    }
    if(cmd==PAL_PM_ENTER) {
        rc=pal_win31_vdd_interval_enter(i,&token,&selector);
        if(rc==PAL_INTERVAL_OK) return reply(f,PAL_PM_OK,token,selector);
        if(rc==PAL_INTERVAL_DEFER) return reply(f,PAL_PM_BUSY,0,0);
        if(rc==PAL_INTERVAL_BAD) return reply(f,PAL_PM_FAULT,0,0);
        return 2;
    }
    rc=pal_win31_vdd_interval_leave(i,token);
    if(rc==PAL_INTERVAL_BAD) return reply(f,PAL_PM_FAULT,0,0);
    if(rc!=PAL_INTERVAL_OK) return 2;
    if(c->switcher && !pal_win31_vdd_switch_released(c->switcher,vm)) {
        pal_win31_vdd_interval_fault(i); return 2;
    }
    return reply(f,PAL_PM_OK,token,0);
}
int PAL_LIFE_CALL pal_vdd_pm_reply_native(unsigned long vm,PAL_VddPmFrame *f)
{
    /* Production cannot omit the wakeup association. The lower
     * level C dispatcher can still be tested in isolation. */
    if(f && low(f->eax)==PAL_PM_REQUEST && low(f->ebx)==PAL_PM_TAG &&
       (!pal_vdd_pm_context.switcher || !pal_vdd_pm_context.interval)) return 2;
    return pal_win31_vdd_pm_reply(&pal_vdd_pm_context,vm,f);
}
