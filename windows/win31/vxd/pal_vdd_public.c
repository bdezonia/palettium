/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_lab_trace.h"
#include "pal_vdd_ingress.h"
#include "pal_vdd_public.h"
#include <limits.h>

PAL_VddPublicContext pal_vdd_public_context;

static int dword(unsigned long v)
{
#if ULONG_MAX > 0xffffffffUL
    return v<=0xffffffffUL;
#else
    (void)v;
    return 1;
#endif
}
int pal_win31_vdd_public_bind(PAL_VddPublicContext *p,PAL_Win31VddRuntime *r,
                             const PAL_VddPublicConfig *c)
{
    unsigned i;
    if(!p || p->runtime || p->busy || !r || !c || (!r->session.runtime && !r->config.system_only) ||
       !c->version || c->version>0xffffu || !c->scope ||
       (!r->config.system_only && (!c->vm_policy || !c->grab ||
       (!r->config.private_lab && (!c->mod_time || !c->message || !c->query_access)))))
        return 0;
    for(i=0;i<8u;++i) if(c->identity[i]<' ' || c->identity[i]>'~') return 0;
    p->runtime=r; p->config=*c;
    p->system_presentation=(r->config.system_only || r->config.private_lab)?PAL_VDD_FULLSCREEN:PAL_VDD_PRESENTATION_UNKNOWN;
    return 1;
}
static int runtime_live(const PAL_Win31VddRuntime *r)
{
    return r && r->booted && !r->failed && (r->session.runtime==r || r->config.system_only) &&
           r->control && r->control->stage==PAL_VDD_START_SYSTEM &&
           !r->control->busy && !r->page->busy && !r->switcher->busy &&
           r->bus.phase==PAL_VDD_BUS_IDLE &&
           !pal_vdd_sched_reentry() && pal_win31_vdd_native_registered(&r->native) &&
           rg_video_map_ready(&r->map) && rg_video_producer_drained(&r->producer,&r->registry);
}
/* Cursor presentation requests set only resident VM metadata. Other
 * VxDs can issue them while Device_Init is still being broadcast,
 * before Sys_VM_Init publishes the first physical owner. The same
 * exact creating system lifetime is required as at bootstrap. */
static int startup_cursor_metadata(const PAL_Win31VddRuntime *r,
                                   PAL_Win31VddService service,
                                   const PAL_VddControlFrame *f)
{
    return (service==PAL_VDD_HIDE_CURSOR || service==PAL_VDD_SET_HCUR_TRACK) &&
           r && r->prepared && !r->booted && !r->failed &&
           r->control && (r->control->stage==PAL_VDD_START_HOOKED ||
                          r->control->stage==PAL_VDD_START_CHECKED) &&
           !r->control->busy && !r->page->busy && !r->switcher->busy &&
           r->bus.phase==PAL_VDD_BUS_IDLE && r->map.phase==RG_MAP_UNINITIALIZED &&
           !pal_vdd_sched_reentry() && pal_win31_vdd_native_registered(&r->native) &&
           f->ebx==r->native.system && f->ebx==r->system.entry.ref.handle &&
           f->ebx==pal_vdd_sched_current() &&
           r->registry.system==&r->system.entry &&
           rg_video_vm_bootstrap_eligible(&r->registry,r->system.entry.ref);
}
static int query(PAL_VddPublicContext *p,PAL_VddControlFrame *f)
{
    PAL_Win31VddRuntime *r=p?p->runtime:0;
    const RG_VideoVm *v;
    int allow=0; /* documented denial even with no qualified context */
    if(p && !p->busy && r && p->config.scope &&
       p->config.scope(p->config.cookie,PAL_VDD_QUERY_ACCESS,f) &&
       runtime_live(r) && f->ebx==pal_vdd_sched_current() &&
       (v=rg_video_vm_find(&r->registry,f->ebx)) &&
       rg_video_map_physical(&r->map,v->ref)) {
        p->busy=1;
        if(p->config.query_access && p->config.query_access(p->config.cookie,v->ref) &&
           runtime_live(r) && f->ebx==pal_vdd_sched_current() &&
           rg_video_map_physical(&r->map,v->ref))
            allow=1;
        p->busy=0;
    }
    f->eflags=allow?f->eflags&~1UL:f->eflags|1UL;
    return 1;
}
static int execute(PAL_VddPublicContext *p,PAL_Win31VddService service,PAL_VddControlFrame *f)
{
    PAL_Win31VddRuntime *r=p->runtime;
    const RG_VideoVm *v;
    PAL_VddGuestRecord *g;
    unsigned long a,b;
    unsigned *pif,*hidden,*track;
    PAL_VddPresentation *presentation;
    if(service==PAL_VDD_GET_VERSION) {
        /* Ring-0 identity of this implementation, not grabber ABI
         * negotiation or claim of hardware/PM readiness. */
        if(!r->control || r->failed || r->native.closed) return 0;
        f->eax=(f->eax&0xffff0000UL)|p->config.version;
        f->esi=(unsigned long)p->config.identity;
        f->eflags&=~1UL;
        return 1;
    }
    if(!runtime_live(r) && !startup_cursor_metadata(r,service,f)) {
        /* Separate a missing live-runtime proof from provider failure. */
        PAL_TRACE(0x69u,service); PAL_TRACE_FREEZE(2u);
        return 0;
    }
    if(service==PAL_VDD_GET_GRAB_RTN) {
        if(!p->config.grab) return 0;
        a=p->config.grab(p->config.cookie);
        if(!a || !dword(a)) return 0;
        f->esi=a; return 1;
    }
    v=rg_video_vm_find(&r->registry,f->ebx);
    if(!v || v->state==RG_VM_STOPPED) return 0;
    g=pal_win31_vdd_session_find(&r->session,v->ref);
    if(g) { pif=&g->pif; hidden=&g->hidden; presentation=&g->presentation; track=&g->track; }
    else if(v==r->registry.system) {
        pif=&p->system_pif; hidden=&p->system_hidden;
        presentation=&p->system_presentation; track=&p->system_track;
    } else return 0;
    switch(service) {
    case PAL_VDD_PIF_STATE:
        if(!p->config.vm_policy || !p->config.vm_policy(p->config.cookie,v->ref,service,f->eax&0xffffUL)) return 0;
        *pif=(unsigned)(f->eax&0xffffUL); return 1;
    case PAL_VDD_HIDE_CURSOR:
        *hidden=f->eax!=0; return 1;
    case PAL_VDD_SET_VM_TYPE:
        if(!p->config.vm_policy || !p->config.vm_policy(p->config.cookie,v->ref,service,f->eax!=0)) return 0;
        if(g && !f->eax) pal_win31_vdd_update_cancel(&r->session,g);
        *presentation=f->eax?PAL_VDD_WINDOWED:PAL_VDD_FULLSCREEN;
        return !g || pal_win31_vdd_update_ordinary(&r->session,g);
    case PAL_VDD_CHECK_UPDATE_SOON:
        /* Input hooks supply the current VM. Unknown presentation cannot
         * discharge a window update, even on a newly reused VM handle. */
        if(v->state!=RG_VM_RUNNABLE || f->ebx!=pal_vdd_sched_current()) return 0;
        if(*presentation==PAL_VDD_FULLSCREEN) return 1;
        return g && pal_win31_vdd_update_hint(&r->session,v->ref);
    case PAL_VDD_SET_HCUR_TRACK:
        *track=1; return 1;
    case PAL_VDD_GET_MOD_TIME:
        if(g && !pal_text_close(&r->session)) return 0;
        a=0;
        /* The provider must write an exact timer value on success;
         * all 32-bit values (including zero and wrap) are valid. */
        if(!p->config.mod_time || !p->config.mod_time(p->config.cookie,v->ref,&a) || !dword(a)) return 0;
        f->eax=a; return 1;
    case PAL_VDD_MSG_CLEAR: case PAL_VDD_MSG_FOREGROUND: case PAL_VDD_MSG_BACKGROUND:
    case PAL_VDD_MSG_TEXT: case PAL_VDD_MSG_CURSOR:
        if(service==PAL_VDD_MSG_TEXT && (!f->esi || !f->ecx ||
             !dword(f->esi) || !dword(f->ecx) || f->ecx-1UL>0xffffffffUL-f->esi)) return 0;
        a=b=0;
        if(!p->config.message || !p->config.message(p->config.cookie,v->ref,service,f,&a,&b)) return 0;
        if(service==PAL_VDD_MSG_CLEAR) {
            if(!a || !b || a>0xffffUL || b>0xffffUL) return 0;
            f->eax=a; f->edx=b;
        }
        return 1;
    default: return 0;
    }
}
int pal_win31_vdd_public_service(PAL_VddPublicContext *p,unsigned service,PAL_VddControlFrame *f)
{
    PAL_VddControlFrame out;
    int ok;
    if(!f || service>=PAL_VDD_SERVICE_COUNT) return 0;
    if(service==PAL_VDD_QUERY_ACCESS) return query(p,f);
    if(!p || !p->runtime || p->busy ||
       !p->config.scope || !p->config.scope(p->config.cookie,(PAL_Win31VddService)service,f)) {
        PAL_TRACE(0x67u,service); PAL_TRACE_FREEZE(2u);
        return 0;
    }
    p->busy=1; out=*f;
    ok=execute(p,(PAL_Win31VddService)service,&out);
    if(ok) *f=out;
    else { PAL_TRACE(0x68u,service); PAL_TRACE_FREEZE(2u); }
    p->busy=0;
    return ok;
}
int PAL_LIFE_CALL pal_vdd_public_dispatch_native(unsigned ordinal,PAL_VddControlFrame *f)
{
    int ok;
    /* Other ring-0 devices may ask permission during a callback.
     * No nested grant; documented CF denial does not poison it. */
    if(f && ordinal==PAL_VDD_QUERY_ACCESS &&
       pal_win31_vdd_ingress_current()->kind!=PAL_VDD_INGRESS_NONE) {
        f->eflags|=1UL; return 1;
    }
    if(!f || !pal_win31_vdd_ingress_enter(PAL_VDD_INGRESS_PUBLIC,ordinal,f->ebx,f)) { PAL_TRACE(0x66u,ordinal); PAL_TRACE_FREEZE(2u); return 0; }
    ok=pal_win31_vdd_public_service(&pal_vdd_public_context,ordinal,f);
    ok=pal_win31_vdd_ingress_leave(PAL_VDD_INGRESS_PUBLIC) && ok;
    if(!ok) { PAL_TRACE(0x63u,ordinal); PAL_TRACE_FREEZE(2u); }
    return ok;
}
