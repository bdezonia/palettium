/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_lab_trace.h"
#include "pal_vdd_ingress.h"
#include "pal_vdd_page_route.h"
PAL_Win31VddPageRoute pal_vdd_page_route;

int pal_win31_vdd_page_route_bind(PAL_Win31VddPageRoute *p,
    RG_VideoMap *map,PAL_Win31VddContext *context,
    PAL_Win31GuestLookup lookup,void *lookup_cookie,
    const PAL_Win31V86Io *client,PAL_Win31PageScope scope,void *scope_cookie)
{
    if(!p || p->map || p->failed || p->busy || !rg_video_map_ready(map) ||
       !context || !context->fence || context->fence->registry!=map->registry ||
       !lookup || !client || !client->current || !client->locate ||
       !client->pte || !client->read || !client->write32 || !scope) return 0;
    p->map_text=0; p->text_cookie=0;
    p->map=map; p->context=context; p->fence=context->fence;
    p->lookup=lookup; p->lookup_cookie=lookup_cookie;
    p->client=client; p->retire_scope=scope; p->retire_cookie=scope_cookie;
    return 1;
}
static PAL_VddPageFailure scope_failure(PAL_Win31VddPageRoute *p,unsigned long vm)
{
    if(!p || p->failed || !p->fence || !p->map || !p->context ||
       p->context->fence!=p->fence || p->fence->registry!=p->map->registry ||
       !p->fence->control) return PAL_PAGE_FAIL_BINDING;
    if(p->fence->control->stage!=PAL_VDD_START_SYSTEM) return PAL_PAGE_FAIL_PHASE;
    if(!pal_win31_vdd_native_registered(p->fence->control->native)) return PAL_PAGE_FAIL_REGISTERED;
    if(!p->fence->scope) return PAL_PAGE_FAIL_NO_SCOPE;
    if(pal_vdd_sched_reentry()) return PAL_PAGE_FAIL_REENTRY;
    if(pal_vdd_sched_current()!=vm) return PAL_PAGE_FAIL_CURRENT;
    if(!p->fence->scope(p->fence->scope_cookie,vm)) return PAL_PAGE_FAIL_PLATFORM;
    if(!rg_video_producer_drained(p->fence->producer,p->fence->registry)) return PAL_PAGE_FAIL_PRODUCER;
    if(!rg_video_map_ready(p->map)) return PAL_PAGE_FAIL_MAP;
    return PAL_PAGE_FAIL_NONE;
}
static int scope(PAL_Win31VddPageRoute *p,unsigned long vm)
{
    return scope_failure(p,vm)==PAL_PAGE_FAIL_NONE;
}
/* Repeat real callback, exact generation, and both independent
 * scope proofs through native code/frame and event publication.
 * A direct-map proof alone is not permission to retire a MOV. */
static int retirement(void *cookie,RG_VideoVmRef ref)
{
    PAL_Win31VddPageRoute *p=cookie;
    return p && p->busy && ref.handle==p->active.handle &&
           ref.generation==p->active.generation && scope(p,ref.handle) &&
           rg_video_vm_resolve(p->map->registry,ref) && p->retire_scope &&
           p->retire_scope(p->retire_cookie,ref) && scope(p,ref.handle);
}
static int fail(PAL_Win31VddPageRoute *p,int attempted)
{
    if(p) {
        p->failed=1;
        if(attempted) {
            /* Possible physical mapping, event or native publication:
             * no further hardware/VMM services here. */
            pal_win31_vdd_context_quarantine(p->context);
            rg_video_map_quarantine(p->map);
        }
    }
    return 0;
}
int pal_win31_vdd_page_route_resolve(PAL_Win31VddPageRoute *p,
                                    unsigned long page,unsigned long vm)
{
    const RG_VideoVm *entry;
    PAL_VddFenceResult rc;
    int ok=0,attempted=0;
    if(!p || p->busy || page<PAL_VDD_APERTURE_FIRST ||
       page>=PAL_VDD_APERTURE_FIRST+PAL_VDD_APERTURE_COUNT) {
        if(p) p->failure=PAL_PAGE_FAIL_INPUT;
        return fail(p,p && p->busy);
    }
    p->failure=scope_failure(p,vm);
    if(p->failure!=PAL_PAGE_FAIL_NONE) return fail(p,0);
    entry=rg_video_vm_find(p->map->registry,vm);
    if(!entry) { p->failure=PAL_PAGE_FAIL_VM; return fail(p,0); }
    p->busy=1; p->active=entry->ref;
    p->admission=PAL_VGA_ADMIT_UNPROVEN;
    p->completion=pal_win31_page_fault(p->map,vm,page);
    if(p->completion==PAL_WIN31_PAGE_NEEDS_PHYSICAL) {
        if(!pal_win31_vdd_context_owner(p->context,p->map,vm))
            p->failure=PAL_PAGE_FAIL_OWNER;
        else {
            p->admission=pal_win31_vdd_context_page(p->context,page);
            if(p->admission==PAL_VGA_ADMIT_DIRECT) {
                rc=pal_win31_vdd_owner_page(p->fence,p->map,vm,page,&p->report);
                attempted=p->report.attempted!=0;
                ok=rc==PAL_VDD_FENCE_OWNER_PAGE;
                if(!ok) p->failure=PAL_PAGE_FAIL_FENCE;
            } else if(p->admission==PAL_VGA_ADMIT_MEDIATE && p->client && p->retire_scope) {
                /* Existing guarded transaction rechecks pure admission;
                 * no extra physical page or retry after retirement. RF
                 * remains refused pending separate native qualification. */
                p->completion=pal_win31_page_native_owner_instruction(p->map,
                    p->context,p->active,page,p->client,retirement,p,0);
                attempted=p->completion==PAL_WIN31_PAGE_TERMINAL;
                ok=p->completion==PAL_WIN31_PAGE_NATIVE_RETIRED;
                if(!ok) p->failure=PAL_PAGE_FAIL_RETIRE;
            } else p->failure=PAL_PAGE_FAIL_ADMISSION;
        }
    } else if(p->completion==PAL_WIN31_PAGE_NEEDS_DECODE && page==0xb8UL && p->map_text) {
        attempted=1;
        ok=p->map_text(p->text_cookie,p->active);
        p->completion=ok?PAL_WIN31_PAGE_TEXT_RAM:PAL_WIN31_PAGE_TERMINAL;
        if(!ok) p->failure=PAL_PAGE_FAIL_FENCE;
    } else if(p->completion==PAL_WIN31_PAGE_NEEDS_DECODE &&
              p->client && p->lookup && p->retire_scope) {
        p->completion=pal_win31_page_native_instruction(p->map,p->lookup,
            p->lookup_cookie,p->active,page,p->client,retirement,p,0);
        attempted=p->completion==PAL_WIN31_PAGE_TERMINAL;
        ok=p->completion==PAL_WIN31_PAGE_NATIVE_RETIRED;
        if(!ok) p->failure=PAL_PAGE_FAIL_RETIRE;
    } else p->failure=PAL_PAGE_FAIL_CLASSIFY;
    /* A consumed result is terminal on any final scope loss. No
     * native callback can return successfully after a partial grant. */
    if(ok) {
        p->failure=scope_failure(p,vm);
        if(p->failure!=PAL_PAGE_FAIL_NONE) { ok=0; attempted=1; }
    }
    p->active.handle=p->active.generation=0; p->busy=0;
    return ok?1:fail(p,attempted);
}
unsigned pal_win31_vdd_page_diagnostic(const PAL_Win31VddPageRoute *p,unsigned long page)
{
    unsigned stage,detail;
    if(!p) return 0x6000u|((unsigned)page&255u);
    switch(p->failure) {
    case PAL_PAGE_FAIL_CLASSIFY: stage=0x73; detail=p->completion; break;
    case PAL_PAGE_FAIL_OWNER: stage=0x74; detail=(unsigned)page; break;
    case PAL_PAGE_FAIL_ADMISSION: stage=0x75; detail=p->admission; break;
    case PAL_PAGE_FAIL_RETIRE: stage=0x76; detail=p->completion; break;
    case PAL_PAGE_FAIL_FENCE:
        if(p->report.pte_alias && p->report.page>=PAL_VDD_APERTURE_FIRST &&
           p->report.page<PAL_VDD_APERTURE_FIRST+PAL_VDD_APERTURE_COUNT) {
            /* 5-bit aperture index and P/U/W bits. A 7 after mapping
             * with failure means the frame identity was wrong. */
            stage=0x7au+(p->report.modified?2u:0u)+(p->report.pte_alias==2u);
            detail=((p->report.page-PAL_VDD_APERTURE_FIRST)<<3)|
                   (unsigned)(p->report.observed_pte&7UL);
        } else {
            stage=p->report.modified?0x79u:(p->report.attempted?0x78u:0x77u);
            detail=p->report.result;
        }
        break;
    case PAL_PAGE_FAIL_NONE: stage=0x60; detail=(unsigned)page; break;
    default: stage=0x72; detail=p->failure; break;
    }
    return (stage<<8)|(detail&255u);
}
/* Existing shadow only: no readback, permission change or new
 * chipset dependency. E0..FF identify the exact faulting page;
 * the other two banks encode the common VGA admission inputs. */
unsigned long pal_win31_vdd_page_layout_diagnostic(const PAL_Win31VddPageRoute *p,
                                                    unsigned long page)
{
    const PAL_VgaRegisterState *r;
    const PAL_VgaOwnerMap *m;
    PAL_VgaEpochStatus epoch;
    unsigned detail,flags;
    if(!p || p->failure!=PAL_PAGE_FAIL_ADMISSION ||
       (p->admission!=PAL_VGA_ADMIT_UNPROVEN && p->admission!=PAL_VGA_ADMIT_BLOCKED) ||
       page<PAL_VDD_APERTURE_FIRST || page>=PAL_VDD_APERTURE_FIRST+PAL_VDD_APERTURE_COUNT) return 0;
    m=p->context?p->context->owner_map:0;
    epoch=pal_vga_owner_map_epoch_status(m);
    if(m && !m->valid && m->loss.reason!=PAL_VGA_LOSS_NONE) {
        const PAL_VgaOwnerLoss *loss=&m->loss;
        unsigned info=loss->index!=255u?loss->index:loss->value;
        if(loss->writing && loss->port==0x3c0u && loss->index!=255u)
            return ((0x40UL|loss->reason)<<16)|((unsigned long)loss->index<<8)|loss->value;
        /* Compact indexed OUT evidence. Never reread a failed device. */
        if(loss->reason==PAL_VGA_LOSS_INDEXED_WRITE && loss->writing && loss->index<64u)
            return ((0x80UL|loss->index)<<16)|((unsigned long)loss->value<<8)|loss->prior;
        return ((unsigned long)((loss->writing?0xd0u:0xc0u)|loss->reason)<<16)|
               ((unsigned long)(loss->port&255u)<<8)|info;
    }
    if(m && m->valid && m->config==PAL_VGA_CONFIG_BLOCKED &&
       m->blocked_write.port && p->admission==PAL_VGA_ADMIT_BLOCKED) {
        const PAL_VgaOwnerWrite *w=&m->blocked_write;
        unsigned stage=w->port==0x3c2u?0x52u:0x50u+w->index;
        return ((unsigned long)stage<<16)|((unsigned long)w->value<<8)|m->blocked_prior;
    }
    if(m && m->valid && m->config==PAL_VGA_CONFIG_SEQUENCE)
        return 0x7f0000UL|(page<<8)|(unsigned long)m->loss.value;
    if(p->admission!=PAL_VGA_ADMIT_UNPROVEN) return 0;
    /* No ambiguous 75:00 fallback on this path. Show exact faulting
     * page and why the pre-existing owner epoch cannot be used. */
    if(epoch!=PAL_VGA_EPOCH_READY)
        return 0x7e0000UL|(page<<8)|(unsigned long)epoch;
    r=m->regs;
    if(m->ops->row_diagnostic) {
        unsigned long board=m->ops->row_diagnostic(m->board,r,(rg_offset)page*4096UL,m->row_failure);
        if(board) return board;
    }
    detail=((r->seq[4]&14u)>>1)|((r->gc[5]&16u)>>1)|((r->gc[6]&15u)<<4);
    flags=(r->seq[0]&3u)|((r->misc&2u)<<1)|((r->gc[5]&3u)<<3)|
          ((r->gc[1]&15u)?32u:0u)|((r->gc[3]&31u)?64u:0u)|
          (r->gc[8]!=255u?128u:0u);
    return ((0xe0UL+page-PAL_VDD_APERTURE_FIRST)<<16)|((unsigned long)detail<<8)|flags;
}
int PAL_LIFE_CALL pal_vdd_page_resolve_native(unsigned long page,unsigned long vm)
{
    int ok;
    PAL_TRACE_EVENT('P',(unsigned)page,0,0);
    if(!pal_win31_vdd_ingress_enter(PAL_VDD_INGRESS_PAGE,vm,page,0)) {
        PAL_TRACE(0x70u,page); PAL_TRACE_FREEZE(2u); return 0;
    }
    ok=pal_win31_vdd_page_route_resolve(&pal_vdd_page_route,page,vm);
    if(!pal_win31_vdd_ingress_leave(PAL_VDD_INGRESS_PAGE)) {
        PAL_TRACE(0x71u,page); PAL_TRACE_FREEZE(2u); return 0;
    }
    if(!ok) {
#ifdef PAL_VDD_LAB_TRACE
        unsigned code=pal_win31_vdd_page_diagnostic(&pal_vdd_page_route,page);
        unsigned long layout=pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,page);
#ifdef PAL_VDD_LAB_COM2
        {
            const PAL_Win31VddContext *c=pal_vdd_page_route.context;
            const PAL_VgaOwnerMap *m=c?c->owner_map:0;
            if(m && pal_vdd_page_route.failure==PAL_PAGE_FAIL_ADMISSION &&
               pal_vga_owner_map_epoch_status(m)==PAL_VGA_EPOCH_READY)
                pal_vdd_lab_page_registers(m->regs->misc,m->regs->seq,m->regs->gc,m->exposed);
        }
        pal_vdd_lab_page_failure((unsigned)page,code,layout);
#endif
        if(layout) pal_vdd_lab_layout((unsigned)(layout>>16),(unsigned)(layout>>8),(unsigned)layout);
        else PAL_TRACE(code>>8,code);
#endif
        PAL_TRACE_FREEZE(2u);
    }
    return ok;
}
