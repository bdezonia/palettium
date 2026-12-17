/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_context.h"
#include "et4k_context.h"
#include "et4k_memory.h"

int pal_win31_vdd_context_bind(PAL_Win31VddContext *c,PAL_Win31VddBus *b,
    const PAL_Win31VddFence *f,const PAL_VgaContextIo *binding,rg_u8 *buf,unsigned n,
    PAL_VgaQualifiedBoard board)
{
    if(!c || c->bus || !b || b->phase!=PAL_VDD_BUS_IDLE || !f ||
       f->control!=b->control || !binding || binding->io!=&b->io ||
       !buf || n<2u || n>65535UL) return 0;
    c->profile=pal_vga_guest_profile(board,binding->capacity);
    if(board!=PAL_VGA_QUALIFIED_NONE && !c->profile) return 0;
    c->board=board; c->exposed=0; c->route_valid=0;
    pal_vga_coverage_forget(&c->coverage);
    c->bus=b; c->fence=f; c->binding=binding; c->buffer=buf; c->size=n;
    pal_vga_access_invalidate(&c->access);
    pal_vga_scratch_forget(&c->scratch);
    return 1;
}
/* Coverage is monotone between restores. The adapter never assumes
 * a departed bank or a later mode change makes a previously exposed
 * physical row clean again. Decode only the qualified existing
 * sequential and bank-zero ordinary replace profiles. */
static void lose_route(PAL_Win31VddContext *c)
{
    c->route_valid=0;
    if(c->exposed) {
        pal_vga_coverage_forget(&c->coverage);
        pal_vga_scratch_forget(&c->scratch);
    }
}
static int row_range(const PAL_Win31VddContext *c,unsigned page,
                     rg_offset *first,rg_offset *last)
{
    const PAL_VgaRegisterState *r=&c->verification;
    rg_offset start=(rg_offset)page*4096UL,end=start+4095UL;
    rg_offset cap=c->binding->capacity;
    PAL_VgaMemAddress a,b;
    PAL_VgaCpuRoute x,y;
    if(!c->route_valid || !c->profile) return 0;
    if((r->seq[4]&14u)==6u) {
        if(c->board==PAL_VGA_QUALIFIED_86BOX_ET4K_1024 &&
           !et4k_memory_bank_valid(cap,c->bank)) return 0;
        if(!pal_vga_memory_sequential(r,cap,start,c->bank&15u,&a) ||
           !pal_vga_memory_sequential(r,cap,end,c->bank&15u,&b)) return 0;
        *first=a.address; *last=b.address;
    } else {
        if(c->bank || !pal_vga_guest_profile_route(c->profile,r,cap,start,1,&x) ||
           !pal_vga_guest_profile_route(c->profile,r,cap,end,1,&y)) return 0;
        *first=x.byte.address; *last=y.byte.address;
    }
    return *first<=*last;
}
static void mark_exposed(PAL_Win31VddContext *c)
{
    rg_offset first,last;
    unsigned j;
    if(!c->exposed) return;
    if(!c->coverage.store || !c->route_valid) {
        pal_vga_coverage_forget(&c->coverage);
        pal_vga_scratch_forget(&c->scratch);
        return;
    }
    for(j=0;j<PAL_VDD_APERTURE_COUNT;++j) {
        if(!(c->exposed&(1UL<<j))) continue;
        if(!row_range(c,PAL_VDD_APERTURE_FIRST+j,&first,&last) ||
           !pal_vga_coverage_mark(&c->coverage,first,last)) {
            pal_vga_coverage_forget(&c->coverage);
            break;
        }
    }
    if(!pal_vga_coverage_clean(&c->coverage,c->scratch.address))
        pal_vga_scratch_forget(&c->scratch);
}
void pal_win31_vdd_context_page(PAL_Win31VddContext *c,unsigned long page)
{
    if(!c) return;
    if(page<PAL_VDD_APERTURE_FIRST ||
       page>=PAL_VDD_APERTURE_FIRST+PAL_VDD_APERTURE_COUNT) {
        lose_route(c);
        pal_vga_coverage_forget(&c->coverage);
        pal_vga_scratch_forget(&c->scratch);
        return;
    }
    c->exposed|=1UL<<(unsigned)(page-PAL_VDD_APERTURE_FIRST);
    mark_exposed(c);
}
static void seed_route(PAL_Win31VddContext *c,const PAL_VgaContextImage *i)
{
    ET4K_ExtRegisters e;
    c->route_valid=0; c->exposed=0; c->bank=0;
    pal_vga_coverage_forget(&c->coverage);
    if(!c->profile) return;
    if(c->board==PAL_VGA_QUALIFIED_86BOX_ET4K_1024) {
        /* Exact existing board binding and qualified segmented state,
         * not a cast of arbitrary extension storage. */
        if(!et4k_context_seed_extra(c->binding,&e,i->extra)) return;
        c->bank=e.bank;
    } else if(c->binding->capture_extra || c->binding->capture_planes ||
              c->binding->restore_extra || c->binding->restore_planes) return;
    if(!pal_vga_coverage_begin(&c->coverage,i->store)) return;
    c->verification=i->regs;
    c->route_valid=1;
}

/* Relevant physical-write observations. Index/data readback is safe
 * only on this selected ordinary VGA profile, never AC/DAC/status.
 * The native OUT has already completed. Word OUT is still atomic;
 * this observes the resulting selector and data before guest resume.
 * Unknown extensions or selectors conservatively end the decode
 * epoch. Before any mapping, this need not destroy known row bytes. */
static void observe_map(PAL_Win31VddContext *c,unsigned port,rg_u8 value)
{
    PAL_VgaRegisterState *r=&c->verification;
    unsigned index,active;
    if(!c->route_valid) return;
    if(port==0x3c4u || port==0x3ceu || port==0x3b4u || port==0x3d4u) {
        active=(r->misc&1u)?0x3d4u:0x3b4u;
        if((port==0x3b4u || port==0x3d4u) && port!=active) { lose_route(c); return; }
        if(pal_vdd_os_in8(port)!=value) { lose_route(c); return; }
        if(port==0x3c4u) r->seq_index=value;
        else if(port==0x3ceu) r->gc_index=value;
        else r->crtc_index=value;
        return;
    }
    switch(port) {
    case 0x3c5u:
        index=r->seq_index;
        if(index>=5u || pal_vdd_os_in8(port-1u)!=index) { lose_route(c); return; }
        r->seq[index]=(rg_u8)pal_vdd_os_in8(port);
        /* A synchronous reset can change extension state; no inference. */
        if(index==0u && (r->seq[0]&3u)!=3u) { lose_route(c); return; }
        break;
    case 0x3cfu:
        index=r->gc_index;
        if(index>=9u || pal_vdd_os_in8(port-1u)!=index) { lose_route(c); return; }
        r->gc[index]=(rg_u8)pal_vdd_os_in8(port);
        break;
    case 0x3c2u:
        r->misc=(rg_u8)pal_vdd_os_in8(0x3ccu);
        if((r->misc&1u)!=(value&1u)) { lose_route(c); return; }
        /* Changing active CRTC address makes its selector unknown. */
        r->crtc_index=(rg_u8)pal_vdd_os_in8((r->misc&1u)?0x3d4u:0x3b4u);
        break;
    case 0x3cdu:
        if(c->board!=PAL_VGA_QUALIFIED_86BOX_ET4K_1024) { lose_route(c); return; }
        c->bank=(rg_u8)pal_vdd_os_in8(port);
        break;
    case 0x3b5u: case 0x3d5u:
        active=(r->misc&1u)?0x3d4u:0x3b4u;
        if(port!=active+1u || r->crtc_index>=25u ||
           pal_vdd_os_in8(active)!=r->crtc_index) lose_route(c);
        return; /* standard CRTC timing is not CPU plane decode */
    case 0x3c0u:
        if((c->access.known&(PAL_VGA_KNOWN_INDEX|PAL_VGA_KNOWN_AC))!=
           (PAL_VGA_KNOWN_INDEX|PAL_VGA_KNOWN_AC) ||
           (c->access.attr_data && (c->access.attr_index&31u)>0x14u)) lose_route(c);
        return; /* standard attributes and DAC do not address VRAM */
    case 0x3c6u: case 0x3c7u: case 0x3c8u: case 0x3c9u:
    case 0x3bau: case 0x3dau:
        return;
    default:
        lose_route(c);
        return;
    }
    mark_exposed(c);
}

/* A contradictory actual foreground read is also evidence loss.
 * Do not attempt to repair an unobserved mapping change. */
static void observe_map_read(PAL_Win31VddContext *c,unsigned port,rg_u8 value)
{
    const PAL_VgaRegisterState *r=&c->verification;
    unsigned active;
    if(!c->route_valid) return;
    active=(r->misc&1u)?0x3d4u:0x3b4u;
    if((port==0x3ccu && value!=r->misc) ||
       (port==0x3c4u && value!=r->seq_index) ||
       (port==0x3c5u && r->seq_index<5u && value!=r->seq[r->seq_index]) ||
       (port==0x3ceu && value!=r->gc_index) ||
       (port==0x3cfu && r->gc_index<9u && value!=r->gc[r->gc_index]) ||
       (port==active && value!=r->crtc_index) ||
       (port==0x3cdu && value!=c->bank))
        lose_route(c);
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
    pal_vga_coverage_forget(&c->coverage); c->route_valid=0;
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
    if(c->scratch.known!=15u && c->coverage.store)
        (void)pal_vga_coverage_choose(&c->coverage,&c->scratch,i->store);
    /* Native ET4000 v0260 rejected CR22. No speculative direct-read
     * fallback; every active board uses the proven scratch path. */
    ok=pal_vga_context_capture(c->binding,i,&c->access,&c->scratch,c->buffer,c->size);
    /* Capture leaves hardware blank and phases normalized. The next
     * restore must establish fresh physical access/scratch evidence. */
    pal_vga_access_invalidate(&c->access);
    pal_vga_scratch_forget(&c->scratch);
    pal_vga_coverage_forget(&c->coverage); c->route_valid=0; c->exposed=0;
    return end(c,ok);
}
static int restore(void *cookie,const void *storage)
{
    PAL_Win31VddContext *c=cookie;
    const PAL_VgaContextImage *i=storage;
    int ok;
    if(!begin(c,i)) return 0;
    ok=pal_vga_context_restore(c->binding,i,&c->verification,&c->scratch,c->buffer,c->size);
    if(!end(c,ok)) return 0;
    c->access=i->access;
    seed_route(c,i);
    return 1;
}
const RG_VideoOps pal_win31_vdd_context_ops={quiet,capture,restore,0};
int pal_win31_vdd_context_initial(PAL_Win31VddContext *c,PAL_VgaContextImage *i,rg_offset row)
{
    int ok;
    if(!c || !c->fence || c->fence->control->stage!=PAL_VDD_START_SYSTEM_INIT ||
       !begin(c,i)) return 0;
    ok=pal_vga_context_capture_initial(c->binding,i,row,c->buffer,c->size);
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
    if(type==PAL_WIN31_IO_WORD_OUT) {
        pal_vdd_os_out16(port,(unsigned)(*acc&0xffffUL));
        observe_map(c,port,(rg_u8)*acc);
        observe_map(c,port+1u,(rg_u8)(*acc>>8));
        pal_vga_access_observe(&c->access,port,1,(rg_u8)*acc);
        pal_vga_access_observe(&c->access,port+1u,1,(rg_u8)(*acc>>8));
    } else if(type==PAL_WIN31_IO_BYTE_OUT) {
        value=(rg_u8)*acc;
        pal_vdd_os_out8(port,value);
        observe_map(c,port,value);
        pal_vga_access_observe(&c->access,port,1,value);
    } else {
        value=(rg_u8)pal_vdd_os_in8(port);
        observe_map_read(c,port,value);
        pal_vga_access_observe(&c->access,port,0,value);
        *acc=(*acc&0xffffff00UL)|value;
    }
    c->port_busy=0;
    return 1;
}
