/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_context.h"
#include "pal_vdd_lab_trace.h"

int pal_win31_vdd_context_bind(PAL_Win31VddContext *c,PAL_Win31VddBus *b,
    const PAL_Win31VddFence *f,const PAL_VgaContextIo *binding,rg_u8 *buf,unsigned n,
    PAL_VgaOwnerMap *owner_map)
{
    if(!c || c->bus || !b || b->phase!=PAL_VDD_BUS_IDLE || !f ||
       f->control!=b->control || !binding || binding->io!=&b->io ||
       !buf || n<2u || n>65535UL ||
       (owner_map && (owner_map->binding!=binding || !owner_map->ops))) return 0;
    if(owner_map && !pal_vga_owner_map_bind_live(owner_map,&b->live)) return 0;
    c->owner_map=owner_map;
    pal_vga_owner_map_clear(owner_map);
    c->bus=b; c->fence=f; c->binding=binding; c->buffer=buf; c->size=n;
    pal_vga_access_invalidate(&c->access);
    pal_vga_scratch_forget(&c->scratch);
    return 1;
}
PAL_VgaOwnerAdmission pal_win31_vdd_context_page(PAL_Win31VddContext *c,unsigned long page)
{
    if(!c || page<PAL_VDD_APERTURE_FIRST ||
       page>=PAL_VDD_APERTURE_FIRST+PAL_VDD_APERTURE_COUNT)
        return PAL_VGA_ADMIT_UNPROVEN;
    return pal_vga_owner_map_expose(c->owner_map,(rg_offset)page*4096UL,&c->scratch);
}

/* Observation may perform only approved readbacks while the already
 * authorized, serialized port callback owns the resident dispatch.
 * No chipset-specific register rules in the Windows adapter. */
static int owner_readback(void *cookie,unsigned port,rg_u8 *out)
{
    PAL_Win31VddContext *c=cookie;
    if(!c || !c->port_busy || !out || !c->bus ||
       c->bus->phase!=PAL_VDD_BUS_IDLE || !c->bus->control ||
       !c->bus->control->native || !pal_vga_resource_ports_contains(&c->bus->control->native->resources.ports,port))
        return 0;
    *out=(rg_u8)pal_vdd_os_in8(port);
    PAL_TRACE_EVENT('B',port,*out,0);
    return 1;
}
/* A closed, serialized refresh may write ordinary index selectors,
 * not data, control, palette or aperture. Keep OS permission checks
 * independent of board-specific requalification policy. */
static int owner_select(void *cookie,unsigned port,rg_u8 value)
{
    PAL_Win31VddContext *c=cookie;
    if(!c || !c->owner_map || c->owner_map->exposed ||
       pal_vga_owner_map_ready(c->owner_map) || !c->port_busy ||
       !c->bus || c->bus->phase!=PAL_VDD_BUS_IDLE || !c->bus->control ||
       !c->bus->control->native ||
       (port!=0x3c4u && port!=0x3ceu &&
        (!c->owner_map->regs || port!=((c->owner_map->regs->misc&1u)?0x3d4u:0x3b4u))) ||
       !pal_vga_resource_ports_contains(&c->bus->control->native->resources.ports,port) ||
       !pal_vga_resource_ports_contains(&c->bus->control->native->resources.ports,port+1u))
        return 0;
    pal_vdd_os_out8(port,value);
    return 1;
}
/* Same real VMM closure for prospective requests and actual
 * readback that differs from the prediction. In the latter case
 * the serialized callback still excludes every competing writer. */
static int close_owner_pages(PAL_Win31VddContext *c,const RG_VideoMap *map,unsigned long vm)
{
    PAL_VddFenceReport report;
    const RG_VideoVm *entry;
    if(pal_win31_vdd_fence_v86(c->fence,&report)!=PAL_VDD_FENCE_V86_CLOSED ||
       report.current!=vm || !rg_video_map_ready(map) ||
       !(entry=rg_video_vm_find(map->registry,vm)) || !rg_video_map_physical(map,entry->ref))
        return 0;
    pal_vga_owner_map_closed(c->owner_map);
    return 1;
}
static int observe(PAL_Win31VddContext *c,const RG_VideoMap *map,unsigned long vm,
                   unsigned port,int writing,rg_u8 value)
{
    PAL_VgaOwnerReadIo io;
    PAL_VgaOwnerObservation result;
    io.cookie=c; io.read=owner_readback; io.select=owner_select;
#ifdef PAL_VDD_LAB_COM2
    {
        PAL_VgaOwnerMap *m=c->owner_map;
        unsigned state=m?((m->valid?1u:0u)|(m->exposed?2u:0u)|(m->config<<2)):0xffu;
        if(m && m->valid && writing && port==0x3c5u && !m->regs->seq_index && value==1u)
            pal_vdd_lab_reset_entry(m->regs->misc,m->regs->seq[1],c->access.known,
                         c->access.attr_index|(c->access.attr_data?0x80u:0u));
        if(m && m->blocked_write.port)
            pal_vdd_lab_first_block(m->blocked_write.port,m->blocked_write.index,
                                    m->blocked_write.value,m->blocked_prior);
        PAL_TRACE_EVENT(writing?'W':'R',port,value,state);
    }
#endif
    result=pal_vga_owner_map_observe(c->owner_map,&io,&c->access,&c->scratch,port,writing,value);
#ifdef PAL_VDD_LAB_COM2
    if(c->owner_map)
        pal_vdd_lab_reset_state(c->owner_map->config,c->owner_map->reset_step,
                                c->owner_map->config==PAL_VGA_CONFIG_PROFILE_RESET);
    if(c->owner_map && c->owner_map->loss.reason &&
       c->owner_map->loss.port==port) {
        const PAL_VgaOwnerLoss *l=&c->owner_map->loss;
        /* Add the retained first loss exactly once in the recorder. */
        pal_vdd_lab_first_loss(l->port,l->index,l->value,l->prior,l->reason);
    }
#endif
    if(result!=PAL_VGA_OBSERVE_OK &&
       (result!=PAL_VGA_OBSERVE_CLOSE || !close_owner_pages(c,map,vm))) return 0;
    pal_vga_access_observe(&c->access,port,writing,value);
    return 1;
}

static int begin(PAL_Win31VddContext *c,const PAL_VgaContextImage *i)
{
    return c && c->bus && !c->port_busy && i && i->binding==c->binding &&
           c->fence->registry && c->fence->registry->owner &&
           c->fence->registry->owner->phase==RG_VIDEO_SWITCHING &&
           pal_win31_vdd_bus_begin(c->bus,c->fence);
}
static int end(PAL_Win31VddContext *c,int ok)
{
    if(pal_win31_vdd_bus_end(c->bus,ok)) return 1;
    pal_vga_access_invalidate(&c->access);
    pal_vga_scratch_forget(&c->scratch);
    pal_vga_owner_map_clear(c->owner_map);
    return 0;
}
static int quiet(void *cookie,void *storage)
{
    PAL_Win31VddContext *c=cookie;
    return begin(c,storage) && end(c,1);
}
static int capture(void *cookie,void *storage)
{
    PAL_Win31VddContext *c=cookie;
    PAL_VgaContextImage *i=storage;
    int ok;
    if(!begin(c,i)) return 0;
    if(!pal_vga_owner_map_ready(c->owner_map)) {
        i->valid=0; i->latches.valid=0;
        return end(c,0);
    }
    if(c->scratch.known!=15u)
        (void)pal_vga_owner_map_choose(c->owner_map,&c->scratch,i->store);
    /* Every active board uses the proven scratch path. */
    ok=pal_vga_context_capture(c->binding,i,&c->access,&c->scratch,c->buffer,c->size);
    /* Capture leaves hardware blank and phases normalized. The next
     * restore must establish fresh physical access/scratch evidence. */
    pal_vga_access_invalidate(&c->access);
    pal_vga_scratch_forget(&c->scratch);
    pal_vga_owner_map_clear(c->owner_map);
    return end(c,ok);
}
static int restore(void *cookie,const void *storage)
{
    PAL_Win31VddContext *c=cookie;
    const PAL_VgaContextImage *i=storage;
    PAL_VgaSeedResult seeded;
    int ok;
    PAL_TRACE(0x4bu,1);
    if(!begin(c,i)) return 0;
    PAL_TRACE(0x4bu,2);
    ok=pal_vga_context_restore(c->binding,i,&c->verification,&c->scratch,c->buffer,c->size);
    if(ok) PAL_TRACE(0x4bu,3);
    /* Restoration and required reachability seed are one transaction.
     * Until end succeeds, the bus/owner remains fenced and unpublished.
     * Port-only test contexts deliberately have no selected map. */
    if(ok && c->owner_map) {
        seeded=pal_vga_owner_map_seed(c->owner_map,i,&c->verification);
        if(seeded!=PAL_VGA_SEED_OK) {
            PAL_TRACE(0x4cu,seeded);
            PAL_TRACE_FREEZE(2u);
            ok=0;
        }
    }
    if(!end(c,ok)) return 0;
    c->access=i->access;
    return 1;
}
const RG_VideoOps pal_win31_vdd_context_ops={quiet,capture,restore,0};
int pal_win31_vdd_context_initial(PAL_Win31VddContext *c,PAL_VgaContextImage *i,rg_offset row)
{
    int ok;
    PAL_TRACE(0x43u,1);
    if(!c || !c->fence || c->fence->control->stage!=PAL_VDD_START_SYSTEM_INIT ||
       !begin(c,i)) return 0;
    PAL_TRACE(0x43u,2);
    ok=pal_vga_context_capture_initial(c->binding,i,row,c->buffer,c->size);
    if(ok) PAL_TRACE(0x43u,3);
    return end(c,ok);
}

/* Association and current owner check only, not scheduler acquisition.
 * The native I/O dispatcher and page hook already qualify their
 * serialized callback scope before accessing the registry. */
int pal_win31_vdd_context_owner(const PAL_Win31VddContext *c,const RG_VideoMap *map,
                                unsigned long vm)
{
    const RG_VideoVm *p;
    const RG_VideoOwner *owner;
    if(!c || !c->bus || !c->fence || !map || c->port_busy ||
       c->bus->phase!=PAL_VDD_BUS_IDLE || c->bus->fence!=c->fence ||
       !c->fence->control || c->bus->control!=c->fence->control ||
       c->fence->control->stage!=PAL_VDD_START_SYSTEM ||
       !pal_win31_vdd_native_registered(c->fence->control->native) ||
       pal_vdd_sched_current()!=vm || pal_vdd_sched_reentry() ||
       !rg_video_map_ready(map) || map->registry!=c->fence->registry)
        return 0;
    owner=map->registry->owner;
    if(!owner || owner->hardware!=c ||
       owner->ops.capture!=pal_win31_vdd_context_ops.capture ||
       owner->ops.restore!=pal_win31_vdd_context_ops.restore) return 0;
    p=rg_video_vm_find(map->registry,vm);
    return p && rg_video_map_physical(map,p->ref)!=0;
}

static int indexed(unsigned port)
{
    return port==0x3c4u || port==0x3ceu || port==0x3b4u || port==0x3d4u;
}
void pal_win31_vdd_context_quarantine(PAL_Win31VddContext *c)
{
    if(!c) return;
    pal_vga_owner_map_clear(c->owner_map);
    pal_vga_scratch_forget(&c->scratch);
    pal_vga_access_invalidate(&c->access);
    if(c->bus && c->bus->phase!=PAL_VDD_BUS_CLOSED) c->bus->phase=PAL_VDD_BUS_FAULT;
    c->port_busy=0;
}
static int port_fault(PAL_Win31VddContext *c)
{
    pal_win31_vdd_context_quarantine(c);
    return 0;
}
int pal_win31_vdd_context_port(PAL_Win31VddContext *c,const RG_VideoMap *map,
                         unsigned long vm,unsigned long type,unsigned port,unsigned long *acc)
{
    const PAL_VgaResourcePorts *ports;
    rg_u8 value;
    if(!acc || !pal_win31_vdd_context_owner(c,map,vm)) return 0;
    ports=&c->bus->control->native->resources.ports;
    if(!pal_vga_resource_ports_contains(ports,port)) return 0;
    if(type==PAL_WIN31_IO_WORD_OUT) {
        if(!indexed(port) || !pal_vga_resource_ports_contains(ports,port+1u)) return 0;
    } else if(type!=PAL_WIN31_IO_BYTE_IN && type!=PAL_WIN31_IO_BYTE_OUT) return 0;
    c->port_busy=1;
    /* The hardware-side map requests closure for unsupported
     * prospective reach, new configuration and reset requalification.
     * Use the actual VMM fence BEFORE the requested OUT. Keep the
     * logical owner and backing; only the normal page route can
     * grant again, once configuration is ready. No chipset rules. */
    if(type!=PAL_WIN31_IO_BYTE_IN && pal_vga_owner_map_needs_fence(c->owner_map,&c->access,&c->scratch,port,
             type==PAL_WIN31_IO_WORD_OUT?2u:1u,(unsigned)*acc) &&
       !close_owner_pages(c,map,vm)) {
        PAL_TRACE_EVENT('F',port,(unsigned)(*acc&65535u),type==PAL_WIN31_IO_WORD_OUT?2u:1u);
        /* Failed prospective closure: no OUT. */
        return port_fault(c);
    }
    if(type!=PAL_WIN31_IO_BYTE_IN) {
        PAL_VgaOwnerReadIo io;
        io.cookie=c; io.read=owner_readback; io.select=owner_select;
        pal_vga_owner_map_prepare_io(c->owner_map,&c->access,port,
               type==PAL_WIN31_IO_WORD_OUT?2u:1u,(unsigned)*acc,&io,&c->scratch);
    }
    if(type==PAL_WIN31_IO_WORD_OUT) {
        PAL_TRACE_EVENT('I',port,(unsigned)(*acc&65535u),2u);
        pal_vdd_os_out16(port,(unsigned)(*acc&0xffffUL));
        if(!observe(c,map,vm,port,1,(rg_u8)*acc) ||
           !observe(c,map,vm,port+1u,1,(rg_u8)(*acc>>8))) return port_fault(c);
    } else if(type==PAL_WIN31_IO_BYTE_OUT) {
        value=(rg_u8)*acc;
        pal_vdd_os_out8(port,value);
        if(!observe(c,map,vm,port,1,value)) return port_fault(c);
    } else {
        value=(rg_u8)pal_vdd_os_in8(port);
        if(!observe(c,map,vm,port,0,value)) return port_fault(c);
        *acc=(*acc&0xffffff00UL)|value;
    }
    c->port_busy=0;
    return 1;
}

static PAL_VgaLiveResult owner_byte(PAL_Win31VddContext *c,
                     const RG_VideoMap *map,RG_VideoVmRef ref,unsigned long page,
                     rg_offset address,unsigned width,unsigned writing,rg_u8 *value,
                     PAL_Win31VddByteGuard guard,void *cookie)
{
    PAL_VgaLiveResult rc;
    rg_u8 data;
    if(!value || width!=1u || address/4096UL!=page ||
       !pal_win31_vdd_context_owner(c,map,ref.handle) ||
       !rg_video_map_physical(map,ref) ||
       !pal_vga_owner_byte_ready(c->owner_map,address,writing) ||
       (guard && !guard(cookie)))
        return PAL_VGA_LIVE_REFUSED;
    /* A resident transfer can temporarily change the address/pipeline
     * registers. Even a simple scalar access uses the same real
     * all-client fence and audited bus as context transfer. */
    if(!close_owner_pages(c,map,ref.handle) || !rg_video_map_physical(map,ref) ||
       !pal_win31_vdd_bus_begin(c->bus,c->fence)) {
        (void)port_fault(c);
        return PAL_VGA_LIVE_FAULT;
    }
    /* VMM fence calls can invalidate an earlier client/code proof.
     * No physical aperture or register access until the fresh check. */
    if(guard && !guard(cookie)) {
        (void)end(c,0);
        return PAL_VGA_LIVE_FAULT;
    }
    data=writing?*value:0;
    rc=guard?pal_vga_owner_byte_guarded(c->owner_map,&c->scratch,address,writing,&data,guard,cookie):
             pal_vga_owner_byte(c->owner_map,&c->scratch,address,writing,&data);
    /* Do not publish a read on a late bus/scope/lifetime failure.
     * A refused hardware precondition after closure is conservatively
     * terminal here: no native callback may retry speculatively. */
    if(!end(c,rc==PAL_VGA_LIVE_DONE) ||
       !pal_win31_vdd_context_owner(c,map,ref.handle) ||
       !rg_video_map_physical(map,ref) || (guard && !guard(cookie))) {
        (void)port_fault(c);
        return PAL_VGA_LIVE_FAULT;
    }
    if(!writing) *value=data;
    return PAL_VGA_LIVE_DONE;
}

PAL_VgaLiveResult pal_win31_vdd_context_byte(PAL_Win31VddContext *c,
                     const RG_VideoMap *map,RG_VideoVmRef ref,unsigned long page,
                     rg_offset address,unsigned width,unsigned writing,rg_u8 *value)
{
    return owner_byte(c,map,ref,page,address,width,writing,value,0,0);
}
PAL_VgaLiveResult pal_win31_vdd_context_byte_checked(PAL_Win31VddContext *c,
                     const RG_VideoMap *map,RG_VideoVmRef ref,unsigned long page,
                     rg_offset address,unsigned width,unsigned writing,rg_u8 *value,
                     PAL_Win31VddByteGuard guard,void *cookie)
{
    if(!guard) return PAL_VGA_LIVE_REFUSED;
    return owner_byte(c,map,ref,page,address,width,writing,value,guard,cookie);
}
