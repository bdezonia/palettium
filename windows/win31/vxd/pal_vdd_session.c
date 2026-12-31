/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_session.h"
#include "pal_vdd_runtime.h"
#include "pal_vdd_ingress.h"

typedef char bios_record_size[sizeof(PAL_BiosInstance)==20?1:-1];

/* Device_Init, serialized by the runtime. The vm_high session owns
 * these registrations. An external guest_bios provider owns its own.
 * A partial list stays linked. Never resubmit it or enable guests. */
void pal_win31_vdd_session_register_bios(PAL_VddSession *s)
{
    static const unsigned ranges[PAL_BIOS_ITEMS][2]={
        {0x449,30},{0x484,7},{0x4a8,4},{0x410,2}
    };
    unsigned i;
    if(!s->runtime || !s->config.vm_high || s->registration_started) return;
    s->registration_started=1;
    for(i=0;i<PAL_BIOS_ITEMS;++i) {
        PAL_BiosInstance *item=&s->bios_items[i];
        item->next=item->previous=0;
        item->linear=ranges[i][0];
        item->bytes=ranges[i][1];
        item->type=0x200;
        if(!pal_vdd_add_instance(item)) return;
        ++s->registered_items;
    }
}

static int same(RG_VideoVmRef a,RG_VideoVmRef b)
{
    return a.handle==b.handle && a.generation==b.generation;
}
int pal_win31_vdd_session_bind(PAL_VddSession *s,PAL_Win31VddRuntime *r,
                              const PAL_VddSessionConfig *c)
{
    unsigned i,j;
    if(!s || s->runtime || s->registration_started || s->registered_items || !r || !c || !c->records || !c->count ||
       !c->seed || c->seed->pending || c->seed->valid ||
       !c->scope || !c->startup_bios || (!!c->guest_bios==!!c->vm_high) ||
       (c->verify_instances && (c->instance_owned || !c->vm_high)) ||
       (c->instance_owned && !c->vm_high) || !c->guest_prepare || !c->refresh ||
       (!!c->seed_extra!=!!c->seed_copy)) return 0;
    if(c->text_page && (c->count!=1 || !c->vm_high ||
       !c->text_page->map || !c->text_page->close || !c->text_page->frame ||
       !c->text_page->nul || c->text_page->handle)) return 0;
    if((c->ordinary_ms && !c->updates) ||
       (!c->ordinary_ms && c->updates==&pal_vdd_vm_updates)) return 0;
    if(c->updates && (!c->updates->arm || !c->updates->cancel || !c->updates->check))
        return 0;
    for(i=0;i<c->count;++i) {
        PAL_VddGuestRecord *g=&c->records[i];
        if(g->storage.phase || g->pages.handle || g->binding.guest ||
           g->critical || g->initialized || g->terminating || g->update_timer ||
           g->update_ticket || g->checking_ticket || g->polls_left || g->display_ticket || g->acknowledged_ticket || g->acknowledged ||
           (c->updates && !g->text) ||
           (!!g->extra!=!!c->seed_extra) || (g->extra && g->extra==c->seed_extra))
            return 0;
        for(j=0;j<i;++j)
            if((g->extra && g->extra==c->records[j].extra) ||
               (g->text && g->text==c->records[j].text)) return 0;
    }
    s->runtime=r; s->config=*c;
    return 1;
}
static int switched(const PAL_VddSession *s)
{
    return s->config.verify_instances || s->config.instance_owned;
}

/* Remember the system's actual page zero at Sys_VM_Init. A failed
 * observation disables guest creation without losing the desktop. */
static void startup_page(PAL_VddSession *s,unsigned long vm)
{
    const PAL_Win31V86Io *io=s->runtime->config.client;
    unsigned long base,a,b,again;
    s->startup_high=s->startup_mapping=0;
    if(s->registered_items!=PAL_BIOS_ITEMS || pal_vdd_sched_reentry() ||
       pal_vdd_sched_current()!=vm || io->current()!=vm ||
       pal_vdd_os_system()!=vm) return;
    base=s->config.vm_high(vm);
    if(base<0x100000UL || base>0xffefffffUL || (base&4095UL) ||
       !pal_win31_v86_pte(io,base,&a) || (a&3UL)!=3UL ||
       !pal_win31_v86_pte(io,0,&b) || ((a^b)&0xfffff007UL) ||
       !pal_win31_v86_pte(io,base,&again) || ((again^a)&0xfffff007UL) ||
       s->config.vm_high(vm)!=base || io->current()!=vm ||
       pal_vdd_sched_current()!=vm || pal_vdd_sched_reentry()) return;
    s->startup_high=base;
    s->startup_mapping=a&0xfffff007UL;
}

int pal_win31_vdd_session_capture(PAL_VddSession *s)
{
    PAL_VgaTextBios bios;
    PAL_Win31VddRuntime *r=s->runtime;
    RG_VideoVmRef ref=r->system.entry.ref;
    int status=s->config.startup_bios(s->config.cookie,ref,&bios);
    if(switched(s) && status==PAL_VDD_FIRMWARE_TEXT) startup_page(s,ref.handle);
    if(status==PAL_VDD_FIRMWARE_UNAVAILABLE) {
        s->seed_unavailable=1;
        return 1;
    }
    return status==PAL_VDD_FIRMWARE_TEXT &&
           pal_vga_text_seed_capture(s->config.seed,&r->map,&r->system,ref,
                                      &bios,s->config.seed_extra,s->config.seed_copy);
}
int pal_win31_vdd_session_accept(PAL_VddSession *s,RG_VideoMapResult rc)
{
    if(s->seed_unavailable) return rc==RG_MAP_OK && !s->config.seed->valid &&
                                    !s->config.seed->pending;
    return pal_vga_text_seed_accept(s->config.seed,&s->runtime->map,rc);
}
PAL_VddGuestRecord *pal_win31_vdd_session_find(PAL_VddSession *s,RG_VideoVmRef ref)
{
    unsigned i;
    if(!s || !s->runtime || !ref.handle || !ref.generation) return 0;
    for(i=0;i<s->config.count;++i) {
        PAL_VddGuestRecord *g=&s->config.records[i];
        if(g->storage.phase==PAL_VGA_VM_STORAGE_ATTACHED &&
           same(g->storage.entry.ref,ref) &&
           rg_video_vm_resolve(&s->runtime->registry,ref)==&g->storage.entry)
            return g;
    }
    return 0;
}
const PAL_Win31GuestBinding *pal_win31_vdd_session_lookup(PAL_VddSession *s,RG_VideoVmRef ref)
{
    PAL_VddGuestRecord *g=pal_win31_vdd_session_find(s,ref);
    if(!g || !g->critical || !same(g->binding.ref,ref) ||
       g->binding.guest!=&g->storage.guest) return 0;
    return &g->binding;
}
static void metadata_clear(PAL_VddGuestRecord *g)
{
    g->binding.ref.handle=g->binding.ref.generation=0;
    g->binding.guest=0;
    g->critical=g->initialized=g->terminating=0;
    g->pif=g->hidden=g->track=0;
    g->presentation=PAL_VDD_PRESENTATION_UNKNOWN;
}
/* A failed free leaves the detached lease intact. Retry once per
 * subsequent Create_VM, only while the record exclusively owns the handle. */
static int retry_detached(PAL_VddSession *s,PAL_VddGuestRecord *g)
{
    unsigned i;
    unsigned long h=g->pages.handle;
    if(!h || h==s->runtime->system_pages.handle ||
       g->pages.lease!=&g->storage.store || g->storage.store.cookie!=&g->pages ||
       g->storage.allocator.cookie!=&g->pages || g->binding.guest ||
       g->storage.guest.memory.slot) return 0;
    for(i=0;i<s->config.count;++i) {
        PAL_VddGuestRecord *other=&s->config.records[i];
        if(other!=g && other->pages.handle==h) return 0;
    }
    return pal_vga_vm_storage_retry(&g->storage)==PAL_VGA_VM_STORAGE_OK;
}

static unsigned create(PAL_VddSession *s,unsigned long handle)
{
    PAL_Win31VddRuntime *r=s->runtime;
    RG_VideoStoreAllocator alloc;
    PAL_VddGuestRecord *g=0;
    unsigned i;
    if(s->closing || !handle || handle==r->native.system ||
       rg_video_vm_find(&r->registry,handle)) return PAL_VDD_CONTROL_FATAL;
    if(s->config.vm_high && s->registered_items!=PAL_BIOS_ITEMS)
        return PAL_VDD_CONTROL_VETO;
    if(switched(s) && !s->startup_high) return PAL_VDD_CONTROL_VETO;
    if(s->seed_unavailable || !s->config.seed->valid) return PAL_VDD_CONTROL_VETO;
    for(i=0;i<s->config.count;++i) {
        PAL_VddGuestRecord *candidate=&s->config.records[i];
        if(candidate->storage.phase==PAL_VGA_VM_STORAGE_PENDING &&
           !retry_detached(s,candidate)) continue;
        if(!g && candidate->storage.phase==PAL_VGA_VM_STORAGE_EMPTY &&
           !candidate->pages.handle && !candidate->pages.lease) g=candidate;
    }
    if(!g) return PAL_VDD_CONTROL_VETO;
    metadata_clear(g);
    if(!pal_win31_page_allocator(&g->pages,&r->config.allocation,&alloc) ||
       pal_vga_vm_storage_create(&g->storage,&r->registry,r->system.binding,
                      g->extra,&alloc,handle,0)!=PAL_VGA_VM_STORAGE_OK)
        return PAL_VDD_CONTROL_VETO;
    /* New native entry is now in the exact roster. Close and audit
     * before the first native callback that can run its client. */
    if(!pal_win31_vdd_runtime_refence(r)) return PAL_VDD_CONTROL_FATAL;
    return PAL_VDD_CONTROL_OK;
}
/* VM_Critical_Init may run with a different current VM. Only the
 * creating guest's high alias is a destination. The serialized roster
 * must give it a writable page zero distinct from every other VM. */
static int private_bda(PAL_VddSession *s,RG_VideoVmRef ref,unsigned long high,
                       unsigned long *mapping)
{
    const RG_VideoVmRegistry *registry=&s->runtime->registry;
    const PAL_Win31V86Io *io=s->runtime->config.client;
    const RG_VideoVm *target=rg_video_vm_resolve(registry,ref),*v;
    unsigned long pte,other;
    if(!target || target==registry->system || target->state!=RG_VM_CREATING ||
       !registry->system || high<0x100000UL || high>0xffefffffUL ||
       (high&4095UL) || s->config.vm_high(ref.handle)!=high ||
       !pal_win31_v86_pte(io,high,&pte) || (pte&3UL)!=3UL) return 0;
    for(v=registry->head;v;v=v->next) {
        unsigned long base;
        if(v==target) continue;
        base=s->config.vm_high(v->ref.handle);
        if(base<0x100000UL || base>0xffefffffUL || (base&4095UL) ||
           base==high || !pal_win31_v86_pte(io,base,&other) || !(other&1UL) ||
           (pte&0xfffff000UL)==(other&0xfffff000UL)) return 0;
    }
    pte&=0xfffff007UL;
    if(*mapping && *mapping!=pte) return 0;
    *mapping=pte;
    return 1;
}

static int critical_context(PAL_VddSession *s,RG_VideoVmRef ref)
{
    const PAL_VddIngress *g=pal_win31_vdd_ingress_current();
    PAL_Win31VddRuntime *r=s->runtime;
    return g->kind==PAL_VDD_INGRESS_CONTROL && !g->poisoned && g->frame &&
           g->a==PAL_VM_CRITICAL_INIT && g->b==ref.handle &&
           g->frame->eax==g->a && g->frame->ebx==g->b &&
           r->control->busy && r->control->stage==PAL_VDD_START_SYSTEM &&
           r->booted && !r->failed && !s->closing &&
           !pal_vdd_sched_reentry() && pal_vdd_sched_current()==ref.handle;
}

/* Switched sessions never fall back to the private-page rule. A trusted
 * platform must certify initialized instance ownership under the same
 * serialized scope. The inactive entry is corroboration only. */
static int switched_bda(PAL_VddSession *s,RG_VideoVmRef ref,unsigned long high,
                        unsigned long *mapping)
{
    const RG_VideoVmRegistry *registry=&s->runtime->registry;
    const PAL_Win31V86Io *io=s->runtime->config.client;
    const RG_VideoVm *target=rg_video_vm_resolve(registry,ref),*v;
    unsigned long pte,low,base,other;
    if(!target || !registry->system || target==registry->system ||
       target->state!=RG_VM_CREATING || s->registered_items!=PAL_BIOS_ITEMS ||
       !io || !io->current || io->current()!=ref.handle ||
       !critical_context(s,ref) ||
       (!s->config.verify_instances && !s->config.instance_owned(s->config.cookie,ref)) ||
       high<0x100000UL || high>0xffefffffUL || (high&4095UL) ||
       s->config.vm_high(ref.handle)!=high ||
       !pal_win31_v86_pte(io,high,&pte) || (pte&7UL)!=7UL ||
       ((s->startup_mapping^pte)&0xfffff000UL) ||
       !pal_win31_v86_pte(io,0,&low) || ((low^pte)&0xfffff007UL)) return 0;
    pte&=0xfffff007UL;
    if(*mapping && *mapping!=pte) return 0;
    for(v=registry->head;v;v=v->next) {
        if(v==target) continue;
        base=s->config.vm_high(v->ref.handle);
        if(base<0x100000UL || base>0xffefffffUL || (base&4095UL) ||
           ((v==registry->system)!=(base==s->startup_high)) ||
           base==high || !pal_win31_v86_pte(io,base,&other) || !other ||
           (other&7UL) || (other&0xe00UL)==0xa00UL ||
           ((other^pte)&0xfffff000UL)) return 0;
    }
    if(io->current()!=ref.handle || !critical_context(s,ref)) return 0;
    *mapping=pte;
    return 1;
}

static int install_switched(PAL_VddSession *s,RG_VideoVmRef ref,unsigned long high,
                            const PAL_VgaTextBios *bios,PAL_VgaTextBios *observed)
{
    const PAL_Win31V86Io *io=s->runtime->config.client;
    unsigned long mapping=0;
    unsigned slice,i;
    /* A stable scope spans this transaction. Audit the live roster
     * before dereferencing aliases and on completion. The common case
     * needs only two short reads and no writes. */
    if(!switched_bda(s,ref,high,&mapping)) return 0;
    for(slice=0;slice<2;++slice) {
        unsigned start=slice?0x484u:0x449u;
        unsigned size=slice?sizeof(bios->high):sizeof(bios->low);
        const rg_u8 *src=slice?bios->high:bios->low;
        rg_u8 *dst=slice?observed->high:observed->low;
        for(i=0;i<size;++i) dst[i]=io->read(high+start+i);
        if(!switched_bda(s,ref,high,&mapping)) return 0;
        for(i=0;i<size;++i) {
            unsigned long a=high+start+i;
            if(dst[i]==src[i]) continue;
            if(s->config.verify_instances || !switched_bda(s,ref,high,&mapping)) return 0;
            pal_vdd_instance_byte(a,src[i]);
            if(!switched_bda(s,ref,high,&mapping) || io->read(a)!=src[i]) return 0;
        }
    }
    if(!switched_bda(s,ref,high,&mapping)) return 0;
    for(i=0;i<sizeof(bios->low);++i) observed->low[i]=io->read(high+0x449u+i);
    for(i=0;i<sizeof(bios->high);++i) observed->high[i]=io->read(high+0x484u+i);
    return switched_bda(s,ref,high,&mapping) &&
           pal_win31_vdd_roster_matches(&s->runtime->fence,ref.handle) &&
           pal_vga_text_seed_bios_matches(s->config.seed,observed);
}

static int install_bda(PAL_VddSession *s,RG_VideoVmRef ref,
                       const PAL_VgaTextBios *bios,PAL_VgaTextBios *observed)
{
    const PAL_Win31V86Io *io=s->runtime->config.client;
    unsigned long high,mapping=0;
    unsigned slice,i,j;
    if(s->config.guest_bios)
        return s->config.guest_bios(s->config.cookie,ref,bios,observed);
    if(switched(s) && !critical_context(s,ref)) return 0;
    high=s->config.vm_high(ref.handle);
    if(switched(s))
        return install_switched(s,ref,high,bios,observed);
    if(!private_bda(s,ref,high,&mapping)) return 0;
    /* Preserve the bytes bordering 449h..466h and 484h..48Ah.
     * Any failure vetoes this unpublished VM, including a partial write. */
    for(slice=0;slice<2;++slice) {
        unsigned start=slice?0x484u:0x449u;
        unsigned size=slice?sizeof(bios->high):sizeof(bios->low);
        const rg_u8 *src=slice?bios->high:bios->low;
        for(i=start&~3u;i<start+size;i+=4) {
            unsigned long value=0;
            for(j=0;j<4;++j) {
                unsigned at=i+j;
                rg_u8 byte=(at>=start && at<start+size)?src[at-start]:io->read(high+at);
                value|=(unsigned long)byte<<(8u*j);
            }
            if(!private_bda(s,ref,high,&mapping)) return 0;
            io->write32(high+i,value);
            if(!private_bda(s,ref,high,&mapping)) return 0;
            for(j=0;j<4;++j)
                if(io->read(high+i+j)!=(rg_u8)(value>>(8u*j))) return 0;
        }
    }
    for(i=0;i<sizeof(observed->low);++i) observed->low[i]=io->read(high+0x449u+i);
    for(i=0;i<sizeof(observed->high);++i) observed->high[i]=io->read(high+0x484u+i);
    return private_bda(s,ref,high,&mapping) &&
           pal_vga_text_seed_bios_matches(s->config.seed,observed);
}

static unsigned critical(PAL_VddSession *s,PAL_VddGuestRecord *g)
{
    PAL_Win31VddRuntime *r=s->runtime;
    PAL_VgaVmStorage *v=&g->storage;
    RG_VideoVmRef ref=v->entry.ref;
    PAL_VgaTextBios observed;
    const PAL_VgaTextBios *bios=pal_vga_text_seed_bios(s->config.seed);
    if(g->critical || v->entry.state!=RG_VM_CREATING || !bios) return PAL_VDD_CONTROL_FATAL;
    if(!install_bda(s,ref,bios,&observed) ||
       pal_vga_vm_storage_seed_text(v,ref,s->config.seed,&observed,
             r->config.buffer,r->config.size)!=PAL_VGA_VM_STORAGE_OK ||
       pal_vga_vm_storage_publish(v,ref)!=PAL_VGA_VM_STORAGE_OK ||
       !s->config.guest_prepare(s->config.cookie,v) ||
       v->guest.memory.slot!=&v->slot || v->guest.binding!=v->binding ||
       rg_video_vm_ready(&r->registry,ref)!=RG_VIDEO_OK)
        return PAL_VDD_CONTROL_VETO;
    g->binding.ref=ref; g->binding.guest=&v->guest;
    g->critical=1;
    /* No grant: registry ready merely permits private dispatch. */
    return PAL_VDD_CONTROL_OK;
}
static int stop(PAL_VddSession *s,PAL_VddGuestRecord *g,int suspend)
{
    PAL_Win31VddRuntime *r=s->runtime;
    RG_VideoVmRef ref=g->storage.entry.ref;
    if(!pal_text_close(s)) return 0;
    /* Cancel exact voluntary selection if this lifetime is halted.
     * Other latest targets survive; a canceled ticket cannot act. */
    pal_win31_vdd_update_cancel(s,g);
    if(!pal_win31_vdd_switch_forget(r->switcher,ref)) return 0;
    return (suspend?rg_video_map_suspend(&r->map,ref):
                    rg_video_map_stop(&r->map,ref))==RG_MAP_OK &&
           pal_win31_vdd_session_refresh(s);
}
int pal_win31_vdd_guest_refresh(void *cookie,PAL_VgaVmStorage *v)
{
    PAL_VgaTimingProfile timing;
    (void)cookie;
    if(!v || v->phase!=PAL_VGA_VM_STORAGE_ATTACHED ||
       v->guest.memory.slot!=&v->slot || v->guest.memory.image!=&v->image ||
       v->guest.binding!=v->binding || v->image.store!=&v->store ||
       !rg_video_can_virtual(&v->slot)) return 0;
    /* Phase zero is the synthetic raster origin for each new snapshot. */
    return pal_vga_timing_vga_profile(&v->image.regs,&timing) &&
           pal_vga_guest_vm_rebase(&v->guest,&timing,0,1,1)==PAL_VGA_GUEST_OK;
}

int pal_win31_vdd_session_refresh(PAL_VddSession *s)
{
    unsigned i;
    for(i=0;i<s->config.count;++i) {
        PAL_VddGuestRecord *g=&s->config.records[i];
        PAL_VgaVmStorage *v=&g->storage;
        if(g->critical && v->entry.state==RG_VM_RUNNABLE &&
           rg_video_vm_guest(&s->runtime->registry,v->entry.ref) &&
           v->guest.timing_serial!=v->slot.snapshot_serial &&
           (!s->config.refresh(s->config.cookie,v) ||
            v->guest.timing_serial!=v->slot.snapshot_serial)) return 0;
    }
    return 1;
}
/* Native lifetime notifications arrive with the incoming handle already
 * enumerated at Create_VM and the departing handle live through Destroy_VM.
 * A veto may leave no attached record. Only its cleanup can have the same
 * one-handle difference. Never permit unrelated unknown VMs. */
static int lifecycle_roster(PAL_VddSession *s,const PAL_VddControlFrame *f)
{
    PAL_Win31VddRuntime *r=s->runtime;
    const PAL_VddIngress *g=pal_win31_vdd_ingress_current();
    if(g->kind!=PAL_VDD_INGRESS_CONTROL || g->poisoned || g->frame!=f ||
       g->a!=f->eax || g->b!=f->ebx || !f->ebx || f->ebx==r->native.system ||
       !r->control->busy || r->control->stage!=PAL_VDD_START_SYSTEM ||
       pal_vdd_sched_reentry()) return 0;
    if(f->eax==PAL_VM_CREATE ||
       ((f->eax==PAL_VM_NOT_EXECUTABLE || f->eax==PAL_VM_DESTROY) &&
        !rg_video_vm_find(&r->registry,f->ebx)))
        return pal_win31_vdd_roster_adding(&r->fence,f->ebx);
    return pal_win31_vdd_roster_matches(&r->fence,pal_vdd_sched_current());
}

unsigned pal_win31_vdd_session_control(PAL_VddSession *s,const PAL_VddControlFrame *f,int *handled)
{
    PAL_Win31VddRuntime *r=s->runtime;
    const RG_VideoVm *v;
    PAL_VddGuestRecord *g;
    PAL_VgaVmStorageResult rc;
    *handled=1;
    switch(f->eax) {
    case PAL_VM_CREATE: case PAL_VM_CRITICAL_INIT: case PAL_VM_INIT:
    case PAL_VM_TERMINATE: case PAL_VM_NOT_EXECUTABLE: case PAL_VM_DESTROY:
    case PAL_VM_SUSPEND: case PAL_VM_RESUME: break;
    default: *handled=0; return PAL_VDD_CONTROL_FATAL;
    }
    if(!r->booted || r->failed || !rg_video_map_ready(&r->map) ||
       !s->config.scope(s->config.cookie,f) || r->page->busy || r->switcher->busy ||
       !rg_video_producer_drained(&r->producer,&r->registry)) return PAL_VDD_CONTROL_FATAL;
    if(switched(s) && !lifecycle_roster(s,f)) {
        if(f->eax==PAL_VM_CREATE || f->eax==PAL_VM_CRITICAL_INIT ||
           f->eax==PAL_VM_INIT) return PAL_VDD_CONTROL_VETO;
        return PAL_VDD_CONTROL_FATAL;
    }
    if(f->eax==PAL_VM_CREATE) return create(s,f->ebx);
    v=rg_video_vm_find(&r->registry,f->ebx);
    if(!v || !(g=pal_win31_vdd_session_find(s,v->ref))) {
        /* An earlier Create_VM veto (including another device's veto)
         * may leave no record. Only destruction/stop can be harmless:
         * scope attests actual native lifetime, no live binding. */
        return !v && (f->eax==PAL_VM_NOT_EXECUTABLE || f->eax==PAL_VM_DESTROY)?
                     PAL_VDD_CONTROL_OK:PAL_VDD_CONTROL_FATAL;
    }
    switch(f->eax) {
    case PAL_VM_CRITICAL_INIT: return critical(s,g);
    case PAL_VM_INIT:
        if(!g->critical || g->initialized || v->state!=RG_VM_RUNNABLE) break;
        if(!pal_text_reserve(s,v->ref)) return PAL_VDD_CONTROL_VETO;
        g->initialized=1;
        if(pal_win31_vdd_update_ordinary(s,g)) return PAL_VDD_CONTROL_OK;
        g->initialized=0;
        return PAL_VDD_CONTROL_VETO;
    case PAL_VM_TERMINATE:
        /* Real mode cleanup can still execute after this notification. */
        if(!g->critical || v->state==RG_VM_STOPPED) break;
        if(!pal_text_close(s)) return PAL_VDD_CONTROL_FATAL;
        g->terminating=1;
        pal_win31_vdd_update_cancel(s,g);
        return PAL_VDD_CONTROL_OK;
    case PAL_VM_SUSPEND:
        return stop(s,g,1)?PAL_VDD_CONTROL_OK:PAL_VDD_CONTROL_FATAL;
    case PAL_VM_RESUME:
        /* v0337: the system VM resumes a newly attached DOS VM before
         * VM_Critical_Init. Acknowledge scheduling only. Leave the VM
         * creating until critical() has published a qualified image. */
        if(!g->critical) {
            if(v->state==RG_VM_CREATING && !g->initialized && !g->terminating &&
               !g->binding.guest && !g->storage.image.valid && !s->closing)
                return PAL_VDD_CONTROL_OK;
            break;
        }
        /* An already runnable VM may also receive a resume. */
        if(v->state==RG_VM_SUSPENDED &&
           rg_video_vm_resume(&r->registry,v->ref)!=RG_VIDEO_OK)
            return PAL_VDD_CONTROL_VETO;
        if(v->state==RG_VM_RUNNABLE && pal_win31_vdd_session_refresh(s) &&
           pal_win31_vdd_update_ordinary(s,g))
            return PAL_VDD_CONTROL_OK;
        break;
    case PAL_VM_NOT_EXECUTABLE:
        return stop(s,g,0) && pal_text_detach(s,v->ref)?
               PAL_VDD_CONTROL_OK:PAL_VDD_CONTROL_FATAL;
    case PAL_VM_DESTROY:
        if(!stop(s,g,0) || !pal_text_release(s,v->ref)) break;
        pal_vga_guest_vm_unbind(&g->storage.guest);
        metadata_clear(g);
        rc=pal_vga_vm_storage_destroy(&g->storage,v->ref);
        /* Failed release retains detached metadata/lease. It cannot
         * be reused, but the stopped native VM can be destroyed. */
        return rc==PAL_VGA_VM_STORAGE_OK || rc==PAL_VGA_VM_STORAGE_RELEASE_PENDING?
                   PAL_VDD_CONTROL_OK:PAL_VDD_CONTROL_FATAL;
    default: break;
    }
    return PAL_VDD_CONTROL_FATAL;
}
