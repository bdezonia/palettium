/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vm_timer.h"
#include "pal_vdd_lab_trace.h"
#include "pal_vdd_runtime.h"

static int runtime_scope(void *cookie,unsigned long current)
{
    PAL_Win31VddRuntime *r=cookie;
    return r && !r->failed && r->prepared && r->config.fence_scope(r->config.cookie,current);
}
static int fence(void *cookie)
{
    PAL_Win31VddRuntime *r=cookie;
    PAL_VddFenceReport report;
    PAL_TRACE(0x42u,0);
    if(!pal_text_close(&r->session)) return 0;
    if(pal_win31_vdd_fence_v86(&r->fence,&report)!=PAL_VDD_FENCE_V86_CLOSED) {
        PAL_TRACE(0x42u,report.result);
        if(report.page) PAL_TRACE(0x4au,report.page);
        return 0;
    }
    pal_vga_owner_map_closed(&r->owner_map);
    return 1;
}
static int arm(void *cookie,const RG_VideoVmRef *ref)
{
    PAL_Win31VddRuntime *r=cookie;
    PAL_VddFenceReport report;
    PAL_VgaEpochStatus epoch;
    PAL_TRACE(0x44u,1);
    if(ref && (epoch=pal_vga_owner_map_epoch_status(&r->owner_map))!=PAL_VGA_EPOCH_READY) {
        PAL_TRACE(0x4du,epoch);
        goto refused;
    }
    if(r->bus.phase!=PAL_VDD_BUS_IDLE ||
       (ref && (!rg_video_vm_physical(&r->registry,*ref) || !pal_vga_owner_map_ready(&r->owner_map))) ||
       (!ref && r->owner.current)) goto refused;
    PAL_TRACE(0x44u,2);
    if(pal_win31_vdd_audit_v86(&r->fence,&report)!=PAL_VDD_FENCE_V86_CLOSED) {
        PAL_TRACE(0x4au,report.page?report.page:report.result);
        goto refused;
    }
    PAL_TRACE(0x44u,3);
    if(!r->config.routes(r->config.cookie,ref) ||
       (r->session.runtime && !pal_win31_vdd_session_refresh(&r->session))) goto refused;
    /* Post-platform proof fresh audit. Never enable a raw client
     * page or port in the arm operation. */
    PAL_TRACE(0x44u,4);
    if(pal_win31_vdd_audit_v86(&r->fence,&report)!=PAL_VDD_FENCE_V86_CLOSED) {
        PAL_TRACE(0x4au,report.page?report.page:report.result);
        goto refused;
    }
    return 1;
refused:
    /* Map coordinator attempts best-effort refence after arm refusal.
     * Preserve the real first reason rather than that cleanup step. */
    PAL_TRACE_FREEZE(2u);
    return 0;
}
static const RG_VideoMapOps map_ops={fence,arm};
static int authorize(void *cookie,RG_VideoVmRef ref)
{
    PAL_Win31VddRuntime *r=cookie;
    PAL_TRACE(0x41u,0);
    return r->control->stage==PAL_VDD_START_SYSTEM_INIT &&
           ref.handle==r->native.system &&
           rg_video_vm_resolve(&r->registry,ref)==&r->system.entry &&
           runtime_scope(r,ref.handle) && r->config.boot_authorize(r->config.cookie,ref);
}
static int capture(void *cookie,void *storage)
{
    PAL_Win31VddRuntime *r=cookie;
    PAL_TRACE(0x43u,0);
    return storage==&r->system.image &&
           pal_win31_vdd_context_initial(&r->context,&r->system.image,r->config.initial_scratch) &&
           (!r->session.runtime || pal_win31_vdd_session_capture(&r->session));
}
static const RG_VideoBootOps boot_ops={authorize,capture};
static int current_io(void *cookie,unsigned long vm)
{
    PAL_Win31VddRuntime *r=cookie;
    return r && r->booted && !r->failed &&
           r->control->stage==PAL_VDD_START_SYSTEM && !r->control->busy &&
           !r->page->busy && !r->switcher->busy &&
           !pal_vdd_sched_reentry() && pal_vdd_sched_current()==vm &&
           r->config.io_scope(r->config.cookie,vm) &&
           pal_text_close(&r->session);
}
static int retire(void *cookie,RG_VideoVmRef ref)
{
    PAL_Win31VddRuntime *r=cookie;
    return r && r->booted && !r->failed && !r->control->busy &&
           !r->switcher->busy && r->page->busy &&
           r->config.retire_scope && r->config.retire_scope(r->config.cookie,ref);
}
static const PAL_Win31GuestBinding *lookup(void *cookie,RG_VideoVmRef ref)
{
    PAL_Win31VddRuntime *r=cookie;
    if(r->session.runtime && ref.handle!=r->native.system)
        return pal_win31_vdd_session_lookup(&r->session,ref);
    return r->config.lookup?r->config.lookup(r->config.cookie,ref):0;
}
static int transition_routes(void *cookie,const RG_VideoVmRef *ref)
{
    /* Even a no-op focus request may leave direct pages exposed.
     * Reclose before asserting the post-transition route contract. */
    return fence(cookie) && arm(cookie,ref);
}
static int device_init(PAL_Win31VddRuntime *r)
{
    const PAL_VgaContextIo *b;
    RG_VideoStoreAllocator allocator;
    PAL_TRACE(0x32u,0);
    if(r->prepared || !pal_win31_vdd_bus_init(&r->bus,r->control)) return 0;
    PAL_TRACE(0x33u,0);
    b=r->config.board(r->config.cookie,&r->bus.io,&r->owner_map);
    if(!b || b->io!=&r->bus.io || r->owner_map.binding!=b ||
       r->config.initial_scratch>=b->capacity/4UL ||
       (PAL_TRACE(0x34u,0), rg_video_owner_init(&r->owner,&pal_win31_vdd_context_ops,&r->context)!=RG_VIDEO_OK) ||
       (PAL_TRACE(0x35u,0), rg_video_vm_init(&r->registry,&r->owner)!=RG_VIDEO_OK) ||
       (PAL_TRACE(0x36u,0), !pal_win31_page_allocator(&r->system_pages,&r->config.allocation,&allocator)) ||
       (PAL_TRACE(0x37u,0), pal_vga_vm_storage_create(&r->system,&r->registry,b,r->config.system_extra,
                       &allocator,r->native.system,1)!=PAL_VGA_VM_STORAGE_OK) ||
       (PAL_TRACE(0x38u,0), !rg_video_producer_bind(&r->producer,&r->registry))) return 0;
    r->fence.control=r->control; r->fence.registry=&r->registry; r->fence.producer=&r->producer;
    r->fence.scope=runtime_scope; r->fence.scope_cookie=r;
    PAL_TRACE(0x39u,0);
    if(!pal_win31_vdd_context_bind(&r->context,&r->bus,&r->fence,b,
                  r->config.buffer,r->config.size,&r->owner_map)) return 0;
    if(r->session.runtime) pal_win31_vdd_session_register_bios(&r->session);
    r->prepared=1;
    return 1;
}
static int switch_scope(void *,PAL_VddSwitchOrigin,unsigned long,const PAL_VddControlFrame *);
static int system_init(PAL_Win31VddRuntime *r)
{
    RG_VideoMapResult result;
    if(r->booted || !r->prepared) return 0;
    PAL_TRACE(0x40u,0);
    result=rg_video_map_bootstrap(&r->map,&r->registry,&map_ops,r,r->system.entry.ref,
                                 &boot_ops,r);
    if(r->session.runtime && !pal_win31_vdd_session_accept(&r->session,result)) return 0;
    if(result!=RG_MAP_OK) return 0;
    PAL_TRACE(0x45u,0);
    if(!rg_video_transition_bind(&r->transition,&r->map,&r->producer) ||
       !pal_win31_vdd_page_route_bind(r->page,&r->map,&r->context,
                       lookup,r,r->config.client,retire,r)) return 0;
    if(r->config.private_lab && r->session.config.text_page) {
        r->page->map_text=pal_text_map; r->page->text_cookie=&r->session;
    }
    r->switcher->control=r->control; r->switcher->transition=&r->transition;
    r->switcher->scope=switch_scope;
    r->switcher->routes=transition_routes; r->switcher->cookie=r;
    r->io->native=&r->native; r->io->map=&r->map;
    r->io->lookup=lookup; r->io->lookup_cookie=r;
    r->io->verify_current=current_io; r->io->proof_cookie=r;
    r->io->physical=&r->context;
    r->booted=1;
    return 1;
}
static int switch_scope(void *cookie,PAL_VddSwitchOrigin origin,
                        unsigned long vm,const PAL_VddControlFrame *frame)
{
    PAL_Win31VddRuntime *r=cookie;
    return r && r->booted && !r->failed && !r->page->busy &&
           r->config.switch_scope(r->config.cookie,origin,vm,frame);
}
static unsigned fail(PAL_Win31VddRuntime *r,unsigned result)
{
    r->failed=1;
    if(r->map.phase!=RG_MAP_UNINITIALIZED) {
        rg_video_map_quarantine(&r->map);
        rg_video_transition_fault(&r->transition);
        pal_win31_vdd_context_quarantine(&r->context);
    }
    /* Leases stay resident on uncertain failure; no access or
     * release across unqualified lifecycle. VMM teardown owns it. */
    return result;
}
static unsigned route(void *cookie,const PAL_VddControlFrame *f)
{
    PAL_Win31VddRuntime *r=cookie;
    PAL_VddSwitchResult sr;
    unsigned rc;
    int handled;
    if(!r || !f || !r->control->busy) return PAL_VDD_CONTROL_FATAL;
    switch(f->eax) {
    case PAL_VM_SYS_CRITICAL_INIT:
        return !r->failed && !r->prepared &&
             r->native.resources.phase==PAL_VDD_RES_RESERVED?PAL_VDD_CONTROL_OK:
             fail(r,PAL_VDD_CONTROL_VETO);
    case PAL_VM_DEVICE_INIT:
        return !r->failed && device_init(r)?PAL_VDD_CONTROL_OK:fail(r,PAL_VDD_CONTROL_VETO);
    case PAL_VM_INIT_COMPLETE:
        return !r->failed && r->prepared && !r->booted &&
               r->bus.phase==PAL_VDD_BUS_IDLE && r->registry.system==&r->system.entry &&
               (r->session.config.updates!=&pal_vdd_vm_updates || pal_poll_install())?
               PAL_VDD_CONTROL_OK:fail(r,PAL_VDD_CONTROL_VETO);
    case PAL_VM_SYS_VM_INIT:
        if(r->failed || !system_init(r)) return fail(r,PAL_VDD_CONTROL_FATAL);
        return PAL_VDD_CONTROL_OK;
    case PAL_VM_SET_DEVICE_FOCUS:
        if(!r->booted || r->failed) return fail(r,PAL_VDD_CONTROL_FATAL);
        /* The exclusive single-system lifetime cannot change owners.
         * A same-owner focus notification is already satisfied; do
         * not queue a save/restore event that could overwrite the
         * immutable entry image. Other device focus is not ours. */
        if(r->config.system_only || r->config.private_lab) {
            if(f->edx && f->edx!=PAL_VDD_DEVICE_ID) return PAL_VDD_CONTROL_OK;
            return f->ebx==r->native.system &&
                   rg_video_map_physical(&r->map,r->system.entry.ref) &&
                   r->config.switch_scope(r->config.cookie,PAL_SWITCH_FOCUS,
                                          r->native.system,f)?
                   PAL_VDD_CONTROL_OK:fail(r,PAL_VDD_CONTROL_FATAL);
        }
        sr=pal_win31_vdd_switch_focus(r->switcher,f);
        return sr==PAL_SWITCH_FATAL?fail(r,PAL_VDD_CONTROL_FATAL):PAL_VDD_CONTROL_OK;
    default:
        /* Explicit real lifecycle policy; no invented success even
         * for unknown notifications. It owns actual VM destruction,
         * seeding, message mode and teardown. */
        if(r->session.runtime) {
            rc=pal_win31_vdd_session_control(&r->session,f,&handled);
            if(handled) return rc==PAL_VDD_CONTROL_FATAL?fail(r,rc):rc;
            if(f->eax==PAL_VM_SYS_VM_TERMINATE || f->eax==PAL_VM_SYSTEM_EXIT ||
               f->eax==PAL_VM_SYS_CRITICAL_EXIT)
                pal_win31_vdd_session_close_updates(&r->session);
        }
        rc=r->config.lifecycle(r->config.cookie,f);
        return rc==PAL_VDD_CONTROL_FATAL?fail(r,rc):rc;
    }
}
int pal_win31_vdd_runtime_bind(PAL_Win31VddRuntime *r,
    PAL_Win31VddControlContext *c,PAL_Win31VddIoContext *io,
    PAL_Win31VddSwitch *sw,PAL_Win31VddPageRoute *page,
    const PAL_Win31VddRuntimeConfig *cfg)
{
    if(!r || r->control || !c || c->native || c->route || c->stage || c->busy ||
       !io || io->native || io->map || !sw || sw->control || sw->transition ||
       sw->busy || sw->handle || sw->closed || sw->failed ||
       !page || page->map || page->busy || page->failed ||
       !cfg || !pal_vga_resource_ports_complete_base(cfg->ports) ||
       !cfg->attest || !cfg->board || !cfg->allocation.allocate ||
       !cfg->allocation.release || !cfg->buffer || cfg->size<2u || cfg->size>65535UL ||
       !cfg->fence_scope || !cfg->boot_authorize || !cfg->routes ||
       !cfg->switch_scope || !cfg->io_scope ||
       (cfg->system_only? (cfg->session || cfg->lookup || cfg->retire_scope):
                         (!cfg->lookup || !cfg->retire_scope)) || !cfg->client ||
       !cfg->client->current || !cfg->client->locate || !cfg->client->pte ||
       !cfg->client->read || !cfg->client->write32 ||
       !cfg->lifecycle) return 0;
    if(cfg->private_lab && (cfg->system_only || !cfg->session ||
       !cfg->session->verify_instances || cfg->session->count!=1)) return 0;
    if(cfg->session) {
        unsigned i;
        if(cfg->session->text_page && !cfg->private_lab) return 0;
        if(cfg->session->seed_extra && cfg->session->seed_extra==cfg->system_extra)
            return 0;
        if(!cfg->session->records || (!!cfg->system_extra!=!!cfg->session->seed_extra))
            return 0;
        for(i=0;i<cfg->session->count;++i)
            if(cfg->system_extra && cfg->session->records[i].extra==cfg->system_extra)
                return 0;
        if(!pal_win31_vdd_session_bind(&r->session,r,cfg->session)) return 0;
    }
    r->config=*cfg; r->control=c; r->io=io; r->switcher=sw; r->page=page;
    c->native=&r->native; c->ports=cfg->ports; c->attest=cfg->attest;
    c->attest_cookie=cfg->cookie; c->route=route; c->route_cookie=r;
    return 1;
}

int pal_win31_vdd_runtime_refence(PAL_Win31VddRuntime *r)
{
    const RG_VideoVm *v;
    const RG_VideoVmRef *ref=0;
    if(!r || r->failed || !r->booted || !rg_video_map_ready(&r->map) ||
       !r->control->busy || !rg_video_producer_drained(&r->producer,&r->registry))
        return 0;
    if(r->owner.current) {
        for(v=r->registry.head;v;v=v->next)
            if(v->slot==r->owner.current) { ref=&v->ref; break; }
        if(!ref) return 0;
    }
    return fence(r) && arm(r,ref);
}

int pal_win31_vdd_runtime_restore_entry(PAL_Win31VddRuntime *r)
{
    RG_VideoVmRef ref;
    if(!r || (!r->config.system_only && !r->config.private_lab) || !r->booted || r->failed ||
       r->entry_restored || !r->control->busy ||
       r->control->stage!=PAL_VDD_START_SYSTEM ||
       r->registry.head!=&r->system.entry || r->registry.system!=&r->system.entry ||
       r->system.entry.next || r->system.slot.snapshot_serial!=1UL ||
       r->system.slot.saved || !r->system.image.valid ||
       r->system.entry.ref.generation!=1UL || r->switcher->handle ||
       !rg_video_map_ready(&r->map)) {
        PAL_TRACE_EXIT(PAL_EXIT_ENTRY);
        return 0;
    }
    ref=r->system.entry.ref;
    if(!rg_video_map_physical(&r->map,ref) ||
       !runtime_scope(r,ref.handle) || !fence(r)) {
        PAL_TRACE_EXIT(PAL_EXIT_FENCE);
        return 0;
    }
    /* The immutable captured entry image must not be overwritten
     * by ordinary capture of the desktop. This is irreversible session
     * teardown, not a switch to a second owner or an alternate grant. */
    r->map.phase=RG_MAP_BUSY;
    r->owner.phase=RG_VIDEO_SWITCHING; r->owner.current=0;
    if(!r->owner.ops.restore(r->owner.hardware,&r->system.image)) {
        PAL_TRACE_EXIT(PAL_EXIT_RESTORE);
        r->owner.phase=RG_VIDEO_FAULT; rg_video_map_quarantine(&r->map); return 0;
    }
    r->owner.phase=RG_VIDEO_IDLE;
    r->system.entry.state=RG_VM_STOPPED;
    rg_video_map_quarantine(&r->map);
    if(!pal_win31_vdd_switch_close(r->switcher)) {
        PAL_TRACE_EXIT(PAL_EXIT_CLOSE);
        return 0;
    }
    pal_win31_vdd_bus_close(&r->bus);
    r->entry_restored=1;
    return 1;
}
int pal_win31_vdd_runtime_release_system(PAL_Win31VddRuntime *r)
{
    PAL_VgaVmStorageResult rc;
    if(!r || !r->entry_restored || r->failed || !r->control->busy ||
       r->owner.phase!=RG_VIDEO_IDLE || r->owner.current ||
       r->system.entry.state!=RG_VM_STOPPED ||
       !runtime_scope(r,r->system.entry.ref.handle)) return 0;
    rc=pal_vga_vm_storage_destroy(&r->system,r->system.entry.ref);
    /* A failed native free retains a detached lease; VMM teardown
     * reclaims system pages. Never re-use or free through a stale VM. */
    if(rc!=PAL_VGA_VM_STORAGE_OK && rc!=PAL_VGA_VM_STORAGE_RELEASE_PENDING) return 0;
    r->booted=0;
    return 1;
}
