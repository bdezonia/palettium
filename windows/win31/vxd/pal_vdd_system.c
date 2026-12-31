/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_lab_trace.h"
#include "pal_vdd_system.h"
#include <string.h>
#include <limits.h>

static int control(unsigned long message)
{
    const PAL_VddIngress *g=pal_win31_vdd_ingress_current();
    return g->kind==PAL_VDD_INGRESS_CONTROL && !g->poisoned &&
           g->frame && g->a==message && g->frame->eax==message &&
           g->frame->ebx==g->b;
}
/* Use actual current system and exact circular roster. No critical
 * section acquisition or yielding; the ingress is a synchronous
 * selected VDD callback. An untracked VM is a hard refusal, not merely
 * an absent registry entry. */
static int sole(PAL_VddSystemPlatform *p,unsigned long vm)
{
    const PAL_VddIngress *g=pal_win31_vdd_ingress_current();
    return p && p->runtime && vm && !p->exited && !g->poisoned &&
           g->kind!=PAL_VDD_INGRESS_NONE && !pal_vdd_sched_reentry() &&
           pal_vdd_os_system()==vm && pal_vdd_sched_current()==vm &&
           pal_vdd_sched_next(vm)==vm && pal_vdd_sched_current()==vm &&
           !pal_vdd_sched_reentry() &&
           (!p->runtime->native.system || p->runtime->native.system==vm);
}
static int same_ref(PAL_VddSystemPlatform *p,RG_VideoVmRef ref)
{
    return p->runtime->registry.system==&p->runtime->system.entry &&
           p->runtime->registry.head==&p->runtime->system.entry &&
           !p->runtime->system.entry.next &&
           ref.handle==p->runtime->native.system && ref.generation==1UL &&
           rg_video_vm_resolve(&p->runtime->registry,ref)==&p->runtime->system.entry;
}
static int attest(void *cookie,unsigned long vm,const PAL_VgaResourcePorts *ports)
{
    PAL_VddSystemPlatform *p=cookie;
    unsigned i;
    if(!p || !ports || ports->count!=p->board.ports.count ||
       !pal_vga_resource_ports_complete_base(ports)) return 0;
    for(i=0;i<ports->count;++i) if(ports->port[i]!=p->board.ports.port[i]) return 0;
    /* The selected compile-time board/capacity is an explicit lab
     * prerequisite, NOT a hardware detection test. Critical init
     * legitimately has no current system VM handle. */
    return !vm?control(PAL_VM_SYS_CRITICAL_INIT):
               control(PAL_VM_DEVICE_INIT) && sole(p,vm);
}
static const PAL_VgaContextIo *board(void *cookie,const PAL_VgaPlaneIo *io,
                                   PAL_VgaOwnerMap *map)
{
    PAL_VddSystemPlatform *p=cookie;
    if(!control(PAL_VM_DEVICE_INIT) || !sole(p,p->runtime->native.system)) return 0;
    return p->board.bind(p->board.cookie,io,map);
}
static int scope(void *cookie,unsigned long vm)
{
    PAL_VddSystemPlatform *p=cookie;
    const PAL_VddIngress *g=pal_win31_vdd_ingress_current();
    if(!sole(p,vm)) return 0;
    switch(g->kind) {
    case PAL_VDD_INGRESS_CONTROL:
        return control(PAL_VM_SYS_VM_INIT) || control(PAL_VM_SET_DEVICE_FOCUS) ||
               control(PAL_VM_SYSTEM_EXIT);
    case PAL_VDD_INGRESS_IO: case PAL_VDD_INGRESS_PAGE:
    case PAL_VDD_INGRESS_SWITCH:
        return g->a==vm;
    default: return 0;
    }
}
/* Read/write only the video-specific BDA slices, using the actual
 * current system VM's low/high aliases of page zero. Require writable
 * same PFN and stable witness. Other BDA/IVT fields never written.
 * Dword RMW preserves neighbors of odd-aligned documented slices. */
typedef struct BiosWitness { unsigned long high,pte; } BiosWitness;
static int bios_witness(PAL_VddSystemPlatform *p,BiosWitness *w)
{
    const PAL_Win31V86Io *io=p->runtime->config.client;
    unsigned long vm=p->runtime->native.system,low,high;
    w->high=0;
    if(!scope(p,vm) || io->current()!=vm || !io->locate(vm,&w->high) ||
       w->high<0x100000UL || w->high>0xffefffffUL || (w->high&4095UL) ||
       !pal_win31_v86_pte(io,0x449UL,&low) ||
       !pal_win31_v86_pte(io,w->high+0x449UL,&high) ||
       (low&3UL)!=3UL || (low&0xfffff007UL)!=(high&0xfffff007UL)) return 0;
    w->pte=low&0xfffff007UL; return 1;
}
static int bios_stable(PAL_VddSystemPlatform *p,const BiosWitness *w)
{
    BiosWitness now;
    return bios_witness(p,&now) && now.high==w->high && now.pte==w->pte;
}
static int bios_read(PAL_VddSystemPlatform *p,const BiosWitness *w,PAL_VgaBiosData *out)
{
    const PAL_Win31V86Io *io=p->runtime->config.client;
    unsigned i;
    if(!bios_stable(p,w)) return 0;
    for(i=0;i<sizeof(out->low);++i) {
        out->low[i]=io->read(w->high+0x449UL+i);
        if(out->low[i]!=io->read(0x449UL+i)) return 0;
    }
    for(i=0;i<sizeof(out->high);++i) {
        out->high[i]=io->read(w->high+0x484UL+i);
        if(out->high[i]!=io->read(0x484UL+i)) return 0;
    }
    return bios_stable(p,w);
}
static int initial(void *cookie,RG_VideoVmRef ref)
{
    PAL_VddSystemPlatform *p=cookie;
    BiosWitness w;
    PAL_VgaBiosData again;
    PAL_TRACE(0x46u,0);
    if(!control(PAL_VM_SYS_VM_INIT) || !same_ref(p,ref) ||
       p->entry_bios_valid || !bios_witness(p,&w) || !bios_read(p,&w,&p->entry_bios) ||
       !bios_read(p,&w,&again) || memcmp(&again,&p->entry_bios,sizeof(again))) return 0;
    /* WIN.COM may already have drawn its splash in graphics mode.
     * BDA bytes are captured and restored verbatim, never interpreted
     * as a text seed or authority to program a mode. The shared
     * bootstrap derives its route from captured hardware state,
     * not the BDA mode/columns/rows fields. */
    PAL_TRACE(0x47u,p->entry_bios.low[0]);
    p->entry_bios_valid=1;
    return 1;
}
static int write_slice(PAL_VddSystemPlatform *p,const BiosWitness *w,
                       unsigned start,const rg_u8 *data,unsigned n)
{
    const PAL_Win31V86Io *io=p->runtime->config.client;
    unsigned offset=start&~3u,i,j;
    unsigned long value,observed;
    while(offset<start+n) {
        if(!bios_stable(p,w)) return 0;
        value=0;
        for(j=0;j<4u;++j) {
            unsigned at=offset+j;
            rg_u8 b=io->read(w->high+at);
            if(b!=io->read(at)) return 0;
            if(at>=start && at<start+n) b=data[at-start];
            value|=(unsigned long)b<<(8u*j);
        }
        if(!bios_stable(p,w)) return 0;
        io->write32(w->high+offset,value);
        if(!bios_stable(p,w)) return 0;
        observed=0;
        for(i=0;i<4u;++i) {
            rg_u8 b=io->read(w->high+offset+i);
            if(b!=io->read(offset+i)) return 0;
            observed|=(unsigned long)b<<(8u*i);
        }
        if(observed!=value) return 0;
        offset+=4u;
    }
    return 1;
}
static int restore_bios(PAL_VddSystemPlatform *p)
{
    BiosWitness w;
    PAL_VgaBiosData observed;
    return p->entry_bios_valid && bios_witness(p,&w) &&
           write_slice(p,&w,0x449,p->entry_bios.low,sizeof(p->entry_bios.low)) &&
           write_slice(p,&w,0x484,p->entry_bios.high,sizeof(p->entry_bios.high)) &&
           bios_read(p,&w,&observed) && !memcmp(&observed,&p->entry_bios,sizeof(observed));
}
static int routes(void *cookie,const RG_VideoVmRef *ref)
{
    PAL_VddSystemPlatform *p=cookie;
    BiosWitness w;
    PAL_VgaBiosData observed;
    if(!ref || !same_ref(p,*ref) || !p->entry_bios_valid || !scope(p,ref->handle) ||
       !rg_video_vm_physical(&p->runtime->registry,*ref)) return 0;
    /* The same raw BDA and hardware snapshot must remain coherent
     * through the initial capture/replay. Once booted, the desktop
     * can legitimately update its current BDA. */
    if(!p->runtime->booted &&
       (!bios_witness(p,&w) || !bios_read(p,&w,&observed) ||
        memcmp(&observed,&p->entry_bios,sizeof(observed)))) {
        PAL_TRACE(0x4cu,0);
        return 0;
    }
    return 1;
}
static int switch_scope(void *cookie,PAL_VddSwitchOrigin origin,unsigned long vm,
                        const PAL_VddControlFrame *f)
{
    PAL_VddSystemPlatform *p=cookie;
    const PAL_VddIngress *g=pal_win31_vdd_ingress_current();
    if(!scope(p,vm)) return 0;
    if(origin==PAL_SWITCH_CLOSE) return control(PAL_VM_SYSTEM_EXIT);
    if(origin==PAL_SWITCH_FOCUS)
        return control(PAL_VM_SET_DEVICE_FOCUS) && f==g->frame && f->ebx==vm;
    /* Same-owner focus never intentionally schedules a switch event. */
    return 0;
}
static int io_scope(void *cookie,unsigned long vm)
{
    return pal_win31_vdd_ingress_current()->kind==PAL_VDD_INGRESS_IO &&
           scope(cookie,vm);
}
static int public_scope(void *cookie,PAL_Win31VddService service,const PAL_VddControlFrame *f)
{
    PAL_VddSystemPlatform *p=cookie;
    const PAL_VddIngress *g=pal_win31_vdd_ingress_current();
    if(!p || !f || g->kind!=PAL_VDD_INGRESS_PUBLIC || g->poisoned ||
       g->frame!=f || g->a!=(unsigned long)service || p->exited) return 0;
    if(service==PAL_VDD_GET_VERSION) return !pal_vdd_sched_reentry();
    /* The grab registration is a device-wide lookup, not a request
     * for f->ebx's VM. Prove the actual sole system lifetime. */
    if(service==PAL_VDD_GET_GRAB_RTN)
        return sole(p,p->runtime->native.system) &&
               same_ref(p,p->runtime->system.entry.ref);
    if(service==PAL_VDD_CHECK_UPDATE_SOON)
        return !p->terminating && !p->rejected && sole(p,f->ebx) &&
               same_ref(p,p->runtime->system.entry.ref);
    return sole(p,f->ebx);
}
static unsigned long grab(void *cookie)
{
    PAL_VddSystemPlatform *p=cookie;
    /* Registration of a real callable endpoint, not successful
     * capture. All grabs are unsupported in this lab (no VMDA/DOS
     * guests); the callback's documented no-result exit is safe. */
    return p->unavailable_grab;
}
static int pm_scope(void *cookie,unsigned long vm,unsigned long frame)
{
    const PAL_VddIngress *g=pal_win31_vdd_ingress_current();
    return g->kind==PAL_VDD_INGRESS_PM && g->a==vm && g->b==frame && sole(cookie,vm);
}
static int display_request(void *cookie,const PAL_VddPmRequest *req,PAL_VddPmReply *reply)
{
    PAL_VddSystemPlatform *p=cookie;
    PAL_Win31VddRuntime *r=p->runtime;
    /* Win3.1 DspDrvr_Addresses. This platform gives all display memory
     * to the sole system VM and preserves its own latch scratch. Since
     * no other VM can claim a page, the caller's save-bits flag never
     * needs invalidation. Do not retain or translate its far pointer. */
    if((!r->config.system_only && !r->config.private_lab) || p->terminating ||
       p->rejected || !same_ref(p,r->system.entry.ref) ||
       (req->gpr[PAL_PM_EAX]&0xffffUL)!=0x000cUL) return 0;
    if(req->gpr[PAL_PM_EDX]&0xffffUL) {
#ifdef PAL_VDD_LAB_TRACE
        pal_vdd_lab_layout(0x6au,req->gpr[PAL_PM_EDX]&255u,
                           (req->gpr[PAL_PM_EDX]>>8)&255u);
        PAL_TRACE_FREEZE(2u);
#endif
        return 0;
    }
    reply->mask=1u<<PAL_PM_EAX;
    reply->gpr[PAL_PM_EAX]=(req->gpr[PAL_PM_EAX]&0xffff0000UL) |
                            (req->gpr[PAL_PM_EBX]&0xffffUL);
    return 1;
}
static int vm_policy(void *cookie,RG_VideoVmRef ref,PAL_Win31VddService op,
                     unsigned long value)
{
    PAL_VddSystemPlatform *p=cookie;
    /* The only supported VM type is full-screen system. No DOS PIF
     * behavior implemented; do not report success for it. */
    return same_ref(p,ref) && sole(p,ref.handle) &&
           op==PAL_VDD_SET_VM_TYPE && !value;
}
static unsigned lifecycle(void *cookie,const PAL_VddControlFrame *f)
{
    PAL_VddSystemPlatform *p=cookie;
    PAL_Win31VddRuntime *r=p->runtime;
    unsigned long system=r->native.system;
    if(!control(f->eax) || pal_win31_vdd_ingress_current()->frame!=f)
        return PAL_VDD_CONTROL_FATAL;
    switch(f->eax) {
    case PAL_VM_BEGIN_PM_APP:
        /* A protected-mode application starts inside an existing VM.
         * Video state and authority are per VM, not per DPMI client.
         * The documented veto applies to this application only.
         * EDX's application bitness has no bearing on video ownership.
         * No image, owner, lease, PM access grant or app state created. */
        return r->booted && !r->failed && r->control->stage==PAL_VDD_START_SYSTEM &&
               f->ebx==system && sole(p,system) && same_ref(p,r->system.entry.ref) &&
               pal_win31_vdd_native_registered(&r->native) &&
               rg_video_map_physical(&r->map,r->system.entry.ref)?
               PAL_VDD_CONTROL_OK:PAL_VDD_CONTROL_VETO;
    case PAL_VM_END_PM_APP:
        /* Notification only, including cleanup after a vetoed start.
         * No application-local video state was allocated. Do not
         * dereference the VM, revoke its image, or veto termination. */
        return PAL_VDD_CONTROL_OK;
    case PAL_VM_CREATE:
        /* A real Create_VM veto prevents that lifetime from ever
         * executing. No map/port grants, no guest backing. Current
         * system still executes; a new handle may be in the roster. */
        if(!r->booted || !system || !f->ebx || f->ebx==system ||
           pal_vdd_sched_current()!=system || pal_vdd_os_system()!=system ||
           pal_vdd_sched_reentry() || p->rejected) return PAL_VDD_CONTROL_FATAL;
        p->rejected=f->ebx; return PAL_VDD_CONTROL_VETO;
    case PAL_VM_NOT_EXECUTABLE: case PAL_VM_DESTROY:
        if(!p->rejected || f->ebx!=p->rejected ||
           rg_video_vm_find(&r->registry,f->ebx)) return PAL_VDD_CONTROL_FATAL;
        if(f->eax==PAL_VM_DESTROY) p->rejected=0;
        return PAL_VDD_CONTROL_OK;
    case PAL_VM_SYS_VM_TERMINATE:
        if(!r->booted || f->ebx!=system || !sole(p,system)) {
            PAL_TRACE_EXIT(PAL_EXIT_TERMINATE);
            return PAL_VDD_CONTROL_FATAL;
        }
        p->terminating=1; return PAL_VDD_CONTROL_OK;
    case PAL_VM_SYSTEM_EXIT:
        /* Registered until this callback completes, not closed at
         * Sys_VM_Terminate: the DOS/real-mode return sequence may
         * still need the aperture. */
        if(!r->booted && r->map.phase==RG_MAP_UNINITIALIZED) {
            p->exited=1; return PAL_VDD_CONTROL_OK;
        }
        if(!sole(p,system) || p->rejected) {
            PAL_TRACE_EXIT(PAL_EXIT_ROSTER);
            return PAL_VDD_CONTROL_FATAL;
        }
        if(!pal_win31_vdd_runtime_restore_entry(r)) return PAL_VDD_CONTROL_FATAL;
        if(!restore_bios(p)) {
            PAL_TRACE_EXIT(PAL_EXIT_CLOSE);
            return PAL_VDD_CONTROL_FATAL;
        }
        if(!pal_win31_vdd_runtime_release_system(r)) {
            PAL_TRACE_EXIT(PAL_EXIT_RELEASE);
            return PAL_VDD_CONTROL_FATAL;
        }
        p->restored=1; p->exited=1;
        return PAL_VDD_CONTROL_OK;
    case PAL_VM_SYS_CRITICAL_EXIT:
        /* System_Exit already restored the captured entry video/BDA or no
         * hardware was ever touched. No late BIOS or VMM calls. */
        return p->exited?PAL_VDD_CONTROL_OK:PAL_VDD_CONTROL_FATAL;
    default: return PAL_VDD_CONTROL_FATAL;
    }
}
int pal_win31_vdd_system_config(PAL_VddSystemPlatform *p,PAL_Win31VddRuntime *r,
    const PAL_VddSystemBoard *b,const PAL_Win31PageServices *pages,
    const PAL_Win31V86Io *client,unsigned long unavailable_grab,PAL_VddSelectedConfig *out)
{
    if(!p || p->runtime || !r || !b || !b->bind ||
       !pal_vga_resource_ports_complete_base(&b->ports) || !pages || !client ||
       !unavailable_grab ||
#if ULONG_MAX > 0xffffffffUL
       unavailable_grab>0xffffffffUL ||
#endif
       !out || !control(PAL_VM_SYS_CRITICAL_INIT)) return 0;
    p->runtime=r; p->board=*b; p->unavailable_grab=unavailable_grab;
    memset(out,0,sizeof(*out));
    out->runtime.ports=&p->board.ports; out->runtime.attest=attest;
    out->runtime.cookie=p; out->runtime.board=board; out->runtime.system_extra=b->extra;
    out->runtime.allocation=*pages; out->runtime.buffer=p->transfer;
    out->runtime.size=sizeof(p->transfer); out->runtime.initial_scratch=17;
    out->runtime.fence_scope=scope; out->runtime.boot_authorize=initial;
    out->runtime.routes=routes; out->runtime.switch_scope=switch_scope;
    out->runtime.io_scope=io_scope; out->runtime.client=client;
    out->runtime.lifecycle=lifecycle; out->runtime.system_only=1;
    out->public_services.cookie=p; out->public_services.version=0x0100;
    memcpy(out->public_services.identity,"PALVDD  ",8);
    out->public_services.scope=public_scope; out->public_services.vm_policy=vm_policy;
    out->public_services.grab=grab;
    /* No fictitious capture, message/mod-time/raw access providers. */
    out->pm.cookie=p; out->pm.scope=pm_scope; out->pm.request=display_request;
    return 1;
}

/* One private DOS text guest. The system retains physical ownership
 * and the immutable entry snapshot. This is a raw link target only. */
static int private_control(void *cookie,const PAL_VddControlFrame *f)
{
    PAL_VddSystemPlatform *p=cookie;
    const PAL_VddIngress *g=pal_win31_vdd_ingress_current();
    unsigned long current=pal_vdd_sched_current();
    return f && g->frame==f && control(f->eax) && !p->exited &&
           !p->terminating && f->ebx && f->ebx!=p->runtime->native.system &&
           current && current==p->runtime->config.client->current() &&
           !pal_vdd_sched_reentry() &&
           pal_vdd_os_system()==p->runtime->native.system;
}

static int private_pm_scope(void *cookie,unsigned long vm,unsigned long frame)
{
    PAL_VddSystemPlatform *p=cookie;
    const PAL_VddIngress *g=pal_win31_vdd_ingress_current();
    if(g->kind!=PAL_VDD_INGRESS_PM || g->a!=vm || g->b!=frame) return 0;
    if(!p->runtime->system.entry.next &&
       p->runtime->registry.head==&p->runtime->system.entry) return pm_scope(cookie,vm,frame);
    return pal_win31_vdd_roster_matches(&p->runtime->fence,vm);
}

/* Called only after validating the frozen ticket. Stop once the maps
 * would save more reads than they cost. The partial tail is literal. */
static int use_repeat_map(const PAL_VddGuestRecord *g,unsigned repaint)
{
    const rg_u8 *data;
    unsigned index,pos,repeats=0;
    index=repaint?g->acknowledged-1:(g->acknowledged==1?1:0);
    data=(const rg_u8 *)&g->text->frame[index];
    for(pos=PAL_GRAB_BLOCK;pos+PAL_GRAB_BLOCK<=sizeof(PAL_VddTextFrame);pos+=PAL_GRAB_BLOCK)
        if(!memcmp(data+pos,data+pos-PAL_GRAB_BLOCK,PAL_GRAB_BLOCK) && ++repeats==3)
            return 1;
    return 0;
}

/* One bit per block, low bit first. Both source versions must be
 * independently readable in this serialized request. */
static int private_changes(PAL_VddSession *s,PAL_VddGuestRecord *g,RG_VideoVmRef ref,
                           unsigned long base,unsigned long ticket,unsigned first,
                           PAL_VddPmReply *reply)
{
    const rg_u8 *old,*now;
    rg_u8 probe;
    unsigned i,pos,n;
    if(!pal_win31_vdd_text_slice(s,ref,ticket,0,1,&probe)) return 0;
    if(base) {
        if(!g->acknowledged || base!=g->acknowledged_ticket || ticket!=g->display_ticket ||
           base==ticket || !pal_win31_vdd_text_slice(s,ref,base,0,1,&probe)) return 0;
        old=(const rg_u8 *)&g->text->frame[g->acknowledged-1];
    } else old=0;
    if(g->acknowledged && ticket==g->acknowledged_ticket)
        now=(const rg_u8 *)&g->text->frame[g->acknowledged-1];
    else now=(const rg_u8 *)&g->text->frame[g->acknowledged==1?1:0];
    for(i=0;i<PAL_GRAB_MAP_BITS;++i) {
        pos=(first+i)*PAL_GRAB_BLOCK;
        if(pos>=sizeof(PAL_VddTextFrame)) break;
        n=sizeof(PAL_VddTextFrame)-pos;
        if(n>PAL_GRAB_BLOCK) n=PAL_GRAB_BLOCK;
        /* Without a baseline, a clear bit repeats the preceding block.
         * First and partial last blocks are always explicit. */
        if(old?memcmp(old+pos,now+pos,n):
           (!pos || n<PAL_GRAB_BLOCK || memcmp(now+pos-PAL_GRAB_BLOCK,now+pos,n)))
            reply->gpr[i/32]|=1UL<<(i%32);
    }
    return 1;
}

/* No guest pointers. Resolve each read against the frozen version again.
 * CF is ordinary unavailability, not a failed register publication. */
static int private_request(void *cookie,const PAL_VddPmRequest *req,PAL_VddPmReply *reply)
{
    PAL_VddSystemPlatform *p=cookie;
    PAL_Win31VddRuntime *r=p->runtime;
    const unsigned long *a=req->gpr;
    const RG_VideoVm *vm;
    PAL_VddGuestRecord *g;
    unsigned long ticket,offset=a[PAL_PM_ESI];
    rg_u8 bytes[PAL_GRAB_BLOCK];
    unsigned n,i;
    if(a[PAL_PM_EAX]!=PAL_PM_GRAB_QUERY && a[PAL_PM_EAX]!=PAL_PM_GRAB_READ &&
       a[PAL_PM_EAX]!=PAL_PM_GRAB_MAP0 && a[PAL_PM_EAX]!=PAL_PM_GRAB_MAP1)
        return display_request(cookie,req,reply);
    if(!r->config.private_lab || p->terminating || p->exited || p->rejected) return 0;
    reply->mask=PAL_PM_CF; reply->carry=1;
    if(a[PAL_PM_EAX]==PAL_PM_GRAB_QUERY && offset==PAL_GRAB_IDENTIFY) {
        if(a[PAL_PM_EBX] || a[PAL_PM_ECX] || a[PAL_PM_EDX] || a[PAL_PM_EDI]) return 1;
        reply->gpr[PAL_PM_EAX]=PAL_PM_GRAB_REPLY;
        reply->gpr[PAL_PM_EBX]=PAL_GRAB_PROVIDER;
        reply->gpr[PAL_PM_ECX]=PAL_GRAB_REVISION;
        reply->gpr[PAL_PM_EDX]=PAL_GRAB_BLOCK;
        reply->gpr[PAL_PM_ESI]=sizeof(PAL_VddTextFrame);
        reply->gpr[PAL_PM_EDI]=PAL_GRAB_MAP_BITS;
        reply->mask|=0x3fu;
        reply->carry=0;
        return 1;
    }
    vm=rg_video_vm_find(&r->registry,a[PAL_PM_EBX]);
    if(!vm || vm==&r->system.entry || a[PAL_PM_EDI] ||
       !(g=pal_win31_vdd_session_find(&r->session,vm->ref))) return 1;
    if(a[PAL_PM_EAX]==PAL_PM_GRAB_QUERY) {
        if(offset>1 || a[PAL_PM_ECX]>PAL_GRAB_CHOOSE || (offset && a[PAL_PM_EDX])) return 1;
        ticket=offset?g->acknowledged_ticket:g->display_ticket;
        if(!pal_win31_vdd_text_slice(&r->session,vm->ref,ticket,0,1,bytes)) return 1;
        reply->gpr[PAL_PM_EAX]=PAL_PM_GRAB_REPLY;
        reply->gpr[PAL_PM_ECX]=vm->ref.generation;
        reply->gpr[PAL_PM_EDX]=ticket;
        reply->gpr[PAL_PM_ESI]=sizeof(PAL_VddTextFrame);
        reply->mask|=0x1du;
        /* An exact baseline echo enables maps. A miss selects a full read. */
        if(a[PAL_PM_EDX] && g->acknowledged && a[PAL_PM_EDX]==g->acknowledged_ticket) {
            reply->gpr[PAL_PM_EDI]=g->acknowledged_ticket;
            reply->mask|=1u<<PAL_PM_EDI;
        } else if(a[PAL_PM_ECX]==PAL_GRAB_CHOOSE && a[PAL_PM_EDX]!=ticket &&
                  !use_repeat_map(g,(unsigned)offset)) {
            reply->gpr[PAL_PM_ESI]|=PAL_GRAB_LITERAL;
        }
    } else if(a[PAL_PM_EAX]!=PAL_PM_GRAB_READ) {
        if(a[PAL_PM_ECX]!=vm->ref.generation ||
           !private_changes(&r->session,g,vm->ref,offset,a[PAL_PM_EDX],
                            a[PAL_PM_EAX]==PAL_PM_GRAB_MAP0?0:PAL_GRAB_MAP_BITS,reply)) return 1;
        reply->mask|=0x3fu;
    } else {
        if(a[PAL_PM_ECX]!=vm->ref.generation || offset>=sizeof(PAL_VddTextFrame) ||
           offset%sizeof(bytes)) return 1;
        n=sizeof(PAL_VddTextFrame)-(unsigned)offset;
        if(n>sizeof(bytes)) n=sizeof(bytes);
        if(!pal_win31_vdd_text_slice(&r->session,vm->ref,a[PAL_PM_EDX],
                                     (unsigned)offset,n,bytes)) return 1;
        /* The dispatcher zeroes the reply, including tail padding. */
        for(i=0;i<n;++i) reply->gpr[i/4]|=(unsigned long)bytes[i]<<((i%4)*8);
        reply->mask|=0x3fu;
    }
    reply->carry=0;
    return 1;
}

static int private_scope(void *cookie,unsigned long vm)
{
    PAL_VddSystemPlatform *p=cookie;
    const PAL_VddIngress *g=pal_win31_vdd_ingress_current();
    if(g->kind==PAL_VDD_INGRESS_CONTROL && g->a>=PAL_VM_CREATE && g->a<=PAL_VM_RESUME)
        return vm==pal_vdd_sched_current() && private_control(p,g->frame);
    if(g->kind==PAL_VDD_INGRESS_PM)
        return !g->poisoned && !p->exited && !p->terminating && !p->rejected &&
               vm==g->a && vm==p->runtime->native.system && vm==pal_vdd_sched_current() &&
               !pal_vdd_sched_reentry();
    if(g->kind==PAL_VDD_INGRESS_PUBLIC && !g->poisoned && g->frame &&
       g->frame->ebx==g->b && !p->exited && !p->terminating)
        return vm && vm==pal_vdd_sched_current() && !pal_vdd_sched_reentry();
    if(g->kind==PAL_VDD_INGRESS_PAGE || g->kind==PAL_VDD_INGRESS_IO) {
        return vm && vm==g->a && !g->poisoned && !p->exited &&
               !pal_vdd_sched_reentry() && vm==pal_vdd_sched_current() &&
               pal_vdd_os_system()==p->runtime->native.system &&
               rg_video_vm_find(&p->runtime->registry,vm)!=0;
    }
    return scope(p,vm);
}

static int private_routes(void *cookie,const RG_VideoVmRef *ref)
{
    PAL_VddSystemPlatform *p=cookie;
    PAL_Win31VddRuntime *r=p->runtime;
    if(!r->booted) return routes(cookie,ref);
    return ref && ref->handle==r->native.system && ref->generation==1UL &&
           p->entry_bios_valid && private_scope(p,pal_vdd_sched_current()) &&
           rg_video_vm_physical(&r->registry,*ref)==&r->system.slot;
}

static int private_io(void *cookie,unsigned long vm)
{
    PAL_VddSystemPlatform *p=cookie;
    return pal_win31_vdd_ingress_current()->kind==PAL_VDD_INGRESS_IO &&
           private_scope(p,vm) && pal_win31_vdd_roster_matches(&p->runtime->fence,vm);
}

static int private_public(void *cookie,PAL_Win31VddService service,
                          const PAL_VddControlFrame *f)
{
    PAL_VddSystemPlatform *p=cookie;
    PAL_Win31VddRuntime *r=p->runtime;
    const PAL_VddIngress *g=pal_win31_vdd_ingress_current();
    if(!r->booted || service==PAL_VDD_GET_VERSION || service==PAL_VDD_GET_GRAB_RTN)
        return public_scope(cookie,service,f);
    return f && g->frame==f && g->kind==PAL_VDD_INGRESS_PUBLIC &&
           g->a==(unsigned long)service && f->ebx &&
           pal_win31_vdd_roster_matches(&r->fence,pal_vdd_sched_current());
}
static int private_policy(void *cookie,RG_VideoVmRef ref,PAL_Win31VddService op,
                          unsigned long value)
{
    PAL_VddSystemPlatform *p=cookie;
    PAL_Win31VddRuntime *r=p->runtime;
    PAL_VddGuestRecord *g;
    if(ref.handle==r->native.system)
        return ref.generation==1 && op==PAL_VDD_SET_VM_TYPE && !value;
    g=pal_win31_vdd_session_find(&r->session,ref);
    return g && !g->terminating &&
           (op==PAL_VDD_PIF_STATE || (op==PAL_VDD_SET_VM_TYPE && value));
}

static int private_seed(void *cookie,RG_VideoVmRef ref,PAL_VgaTextBios *bios)
{
    PAL_VddSystemPlatform *p=cookie;
    if(!control(PAL_VM_SYS_VM_INIT) || !same_ref(p,ref) || !p->entry_bios_valid)
        return PAL_VDD_FIRMWARE_FAILED;
    if(p->entry_bios.low[0]!=3) return PAL_VDD_FIRMWARE_UNAVAILABLE;
    *bios=p->entry_bios;
    return PAL_VDD_FIRMWARE_TEXT;
}

/* The runtime resolves non-system guests via session_lookup. The
 * physical system owner never has a private guest binding. */
static const PAL_Win31GuestBinding *private_lookup(void *cookie,RG_VideoVmRef ref)
{
    PAL_VddSystemPlatform *p=cookie;
    return pal_win31_vdd_session_lookup(&p->runtime->session,ref);
}

/* The private guest cannot bypass its emulated ports and store. Record
 * accepted writes at the event, independent of display polling or delivery.
 * The desktop has direct hardware access and cannot use this clock. */
static void private_written(void *cookie)
{
    PAL_VddPrivatePlatform *lab=cookie;
    lab->modified_ms=lab->system_ms();
    lab->modified_ref=lab->guest.storage.entry.ref;
}
static int private_prepare(void *cookie,PAL_VgaVmStorage *v)
{
    PAL_VddPrivatePlatform *lab=cookie;
    if(v!=&lab->guest.storage || !lab->desktop.board.guest_prepare(cookie,v)) return 0;
    if(lab->system_ms) {
        v->guest.written_cookie=lab;
        v->guest.written=private_written;
        private_written(lab); /* initial private text image */
    }
    return 1;
}
static int private_mod_time(void *cookie,RG_VideoVmRef ref,unsigned long *out)
{
    PAL_VddPrivatePlatform *lab=cookie;
    PAL_Win31VddRuntime *r=lab->desktop.runtime;
    PAL_VddGuestRecord *g=&lab->guest;
    if(!lab->system_ms || ref.handle!=lab->modified_ref.handle ||
       ref.generation!=lab->modified_ref.generation ||
       private_lookup(cookie,ref)!=&g->binding || g->terminating ||
       g->storage.guest.written!=private_written || g->storage.guest.written_cookie!=lab ||
       !rg_video_map_guest(&r->map,ref)) return 0;
    *out=lab->modified_ms;
    return 1;
}

static int private_retire(void *cookie,RG_VideoVmRef ref)
{
    /* desktop is the first member of the private platform. */
    PAL_VddPrivatePlatform *lab=cookie;
    PAL_VddSystemPlatform *p=&lab->desktop;
    PAL_Win31VddRuntime *r=p->runtime;
    const PAL_VddIngress *in=pal_win31_vdd_ingress_current();
    PAL_VddGuestRecord *g=&lab->guest;
    unsigned long high=0,status=0xffffffffUL;
    if(!lab->undebugged_status || in->kind!=PAL_VDD_INGRESS_PAGE ||
       in->b<0xb8UL || in->b>0xbfUL || p->terminating || r->session.closing ||
       ref.handle==r->native.system || !private_scope(p,ref.handle) ||
       r->config.client->current()!=ref.handle ||
       !g->initialized || g->terminating || g->presentation!=PAL_VDD_WINDOWED ||
       g->storage.entry.state!=RG_VM_RUNNABLE ||
       private_lookup(p,ref)!=&g->binding || !rg_video_map_guest(&r->map,ref) ||
       !pal_win31_vdd_roster_matches(&r->fence,ref.handle) ||
       !r->config.client->locate(ref.handle,&high) || !high ||
       high!=r->session.config.vm_high(ref.handle)) return 0;
    /* Exact v0343 lab observation only. Do not assign meanings to
     * individual bits or infer the instruction's origin from this value. */
    if(!lab->undebugged_status(ref.handle,&status) || status!=0x4000UL ||
       !private_scope(p,ref.handle) || r->config.client->current()!=ref.handle)
        return 0;
    return lab->instruction_scope && lab->instruction_scope(ref,in->b);
}

int pal_win31_vdd_private_config(PAL_VddPrivatePlatform *lab,PAL_Win31VddRuntime *r,
    const PAL_VddSystemBoard *b,const PAL_Win31PageServices *pages,
    const PAL_Win31V86Io *client,unsigned long grab_address,
    unsigned long (*vm_high)(unsigned long),PAL_VddSelectedConfig *out)
{
    PAL_VddSessionConfig *s;
    PAL_VddSystemPlatform *p;
    if(!lab || !b || !b->guest_prepare || !vm_high ||
       (!!b->extra!=!!b->seed_copy) || (!!b->extra!=!!b->seed_extra) ||
       (!!b->extra!=!!b->guest_extra) ||
       (b->extra && (b->extra==b->seed_extra || b->extra==b->guest_extra ||
                    b->seed_extra==b->guest_extra))) return 0;
    p=&lab->desktop;
    if(!pal_win31_vdd_system_config(p,r,b,pages,client,grab_address,out)) return 0;
    s=&lab->session;
    if(lab->text_page.map) s->text_page=&lab->text_page;
    s->cookie=p; s->scope=private_control; s->startup_bios=private_seed;
    s->records=&lab->guest; s->count=1; s->seed=&lab->seed;
    s->seed_copy=b->seed_copy; s->seed_extra=b->seed_extra;
    lab->guest.extra=b->guest_extra; lab->guest.text=&lab->frames;
    s->vm_high=vm_high; s->verify_instances=1;
    s->guest_prepare=private_prepare; s->refresh=pal_win31_vdd_guest_refresh;
    s->updates=&pal_vdd_vm_updates; s->ordinary_ms=40;
    out->pm.scope=private_pm_scope; out->pm.request=private_request;
    out->public_services.scope=private_public;
    out->public_services.vm_policy=private_policy;
    if(lab->system_ms) out->public_services.mod_time=private_mod_time;
    out->runtime.system_only=0; out->runtime.private_lab=1;
    out->runtime.session=s; out->runtime.fence_scope=private_scope;
    out->runtime.routes=private_routes; out->runtime.io_scope=private_io;
    out->runtime.lookup=private_lookup; out->runtime.retire_scope=private_retire;
    return 1;
}
