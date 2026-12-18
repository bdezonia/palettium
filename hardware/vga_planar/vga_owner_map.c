/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_owner_map.h"
#include "vga_guest_profile.h"

#define APERTURE_START 0xa0000UL
#define APERTURE_END   0xc0000UL
#define BLOCK_BYTES    4096UL
#define BLOCKS         32u

int pal_vga_owner_map_bind(PAL_VgaOwnerMap *m,const PAL_VgaContextIo *b,
                            const PAL_VgaOwnerMapOps *ops,void *state)
{
    if(!m || m->binding || !b || !b->io || !ops || !ops->seed || !ops->rows)
        return 0;
    m->binding=b; m->ops=ops; m->board=state;
    pal_vga_owner_map_clear(m);
    return 1;
}
void pal_vga_owner_map_clear(PAL_VgaOwnerMap *m)
{
    if(!m) return;
    m->valid=0; m->ever_exposed=0; m->exposed=0; m->regs=0;
    m->config=PAL_VGA_CONFIG_STABLE;
    pal_vga_coverage_forget(&m->coverage);
}
int pal_vga_owner_map_seed(PAL_VgaOwnerMap *m,const PAL_VgaContextImage *i,
                            PAL_VgaRegisterState *regs)
{
    if(!m) return 0;
    pal_vga_owner_map_clear(m);
    if(!m->binding || !m->ops || !i || i->binding!=m->binding ||
       !i->valid || !i->regs.valid || !i->store ||
       i->store->capacity!=m->binding->capacity || !regs || regs==&i->regs ||
       !m->ops->seed(m->board,i) || !pal_vga_coverage_begin(&m->coverage,i->store))
        return 0;
    *regs=i->regs; m->regs=regs; m->valid=1;
    return 1;
}

/* Monotone union of all potentially writable rows of exposed blocks. */
static void lose(PAL_VgaOwnerMap *m,PAL_VgaScratchShadow *scratch)
{
    m->valid=0;
    if(m->config!=PAL_VGA_CONFIG_STABLE) m->config=PAL_VGA_CONFIG_BLOCKED;
    /* A contradiction/unknown event after previous exposure might
     * indicate lost history, even if those pages were since closed.
     * Unlike an observed ordinary layout transition, do not infer
     * that its effect was confined to the current aperture. */
    if(m->ever_exposed) {
        pal_vga_coverage_forget(&m->coverage);
        pal_vga_scratch_forget(scratch);
    }
}
static void mark(PAL_VgaOwnerMap *m,PAL_VgaScratchShadow *scratch)
{
    rg_offset start,first,last;
    unsigned j;
    if(!m->exposed) return;
    if(!m->coverage.store || !m->valid || !pal_vga_owner_map_ready(m)) {
        pal_vga_coverage_forget(&m->coverage);
        pal_vga_scratch_forget(scratch);
        return;
    }
    for(j=0;j<BLOCKS;++j) {
        if(!(m->exposed&(1UL<<j))) continue;
        start=APERTURE_START+(rg_offset)j*BLOCK_BYTES;
        if(!m->ops->rows(m->board,m->regs,m->binding->capacity,
                         start,start+BLOCK_BYTES-1UL,&first,&last) ||
           !pal_vga_coverage_mark(&m->coverage,first,last)) {
            pal_vga_coverage_forget(&m->coverage);
            break;
        }
    }
    if(scratch && !pal_vga_coverage_clean(&m->coverage,scratch->address))
        pal_vga_scratch_forget(scratch);
}
int pal_vga_owner_map_expose(PAL_VgaOwnerMap *m,rg_offset start,
                              PAL_VgaScratchShadow *scratch)
{
    if(!pal_vga_owner_map_ready(m)) return 0;
    if(!m || !m->binding) {
        pal_vga_scratch_forget(scratch);
        return 1;
    }
    if(start<APERTURE_START || start>=APERTURE_END || start%BLOCK_BYTES) {
        lose(m,scratch);
        pal_vga_coverage_forget(&m->coverage);
        pal_vga_scratch_forget(scratch);
        return 0;
    }
    m->ever_exposed=1;
    m->exposed|=1UL<<(unsigned)((start-APERTURE_START)/BLOCK_BYTES);
    mark(m,scratch);
    return 1;
}
/* Normalize an atomic indexed word without replaying two actual
 * OUTs. For a scalar data OUT use the last observed selector. */
static int data_out(const PAL_VgaRegisterState *r,unsigned *port,unsigned width,
                    unsigned *value,unsigned *index)
{
    if(width==2u) {
        if(*port!=0x3c4u && *port!=0x3ceu && *port!=0x3b4u && *port!=0x3d4u)
            return 0;
        *index=*value&255u; *value=(*value>>8)&255u; ++*port;
        return 1;
    }
    if(width!=1u) return 0;
    *value&=255u;
    switch(*port) {
    case 0x3c5u: *index=r->seq_index; return 1;
    case 0x3cfu: *index=r->gc_index; return 1;
    case 0x3b5u: case 0x3d5u: *index=r->crtc_index; return 1;
    default: *index=0; return 1;
    }
}

/* Decide what kind of transition a known write can begin. Unknown
 * extension configuration is not a recoverable reset. Merely
 * selecting a register has no memory/configuration effect. */
static PAL_VgaOwnerConfig next_config(const PAL_VgaOwnerMap *m,
                  const PAL_VgaAccessState *a,unsigned port,unsigned width,unsigned value)
{
    const PAL_VgaRegisterState *r=m->regs;
    unsigned index,active=(r->misc&1u)?0x3d4u:0x3b4u;
    PAL_VgaOwnerConfig state=m->config;
    if(state==PAL_VGA_CONFIG_BLOCKED) return state;
    if(!data_out(r,&port,width,&value,&index)) return PAL_VGA_CONFIG_BLOCKED;
    switch(port) {
    case 0x3c5u:
        if(index==0u) {
            if((value&3u)==3u)
                return (r->seq[0]&3u)==3u || state==PAL_VGA_CONFIG_RESET ?
                       state:PAL_VGA_CONFIG_BLOCKED;
            if((value&3u)==1u && (r->seq[1]&0x20u) && m->ops->standard_reset &&
               ((r->seq[0]&3u)==3u || state==PAL_VGA_CONFIG_RESET))
                return PAL_VGA_CONFIG_RESET;
            return PAL_VGA_CONFIG_BLOCKED;
        }
        if(index==1u) {
            if(state==PAL_VGA_CONFIG_RESET && !(value&0x20u))
                return PAL_VGA_CONFIG_BLOCKED;
            if(((r->seq[1]^value)&~0x20u) && state!=PAL_VGA_CONFIG_RESET)
                return PAL_VGA_CONFIG_BLOCKED;
            return state;
        }
        if(index<5u) return state;
        break;
    case 0x3c2u:
        return value==r->misc || state==PAL_VGA_CONFIG_RESET ?
               state:PAL_VGA_CONFIG_BLOCKED;
    case 0x3cfu:
        if(index<9u) return state;
        break;
    case 0x3b5u: case 0x3d5u:
        if(port==active+1u && index<25u) return state;
        break;
    case 0x3c0u:
        if(a && (a->known&(PAL_VGA_KNOWN_INDEX|PAL_VGA_KNOWN_AC))==
           (PAL_VGA_KNOWN_INDEX|PAL_VGA_KNOWN_AC) &&
           (!a->attr_data || (a->attr_index&31u)<=0x14u)) return state;
        break;
    case 0x3c4u: case 0x3ceu:
    case 0x3b4u: case 0x3d4u:
    case 0x3c6u: case 0x3c7u: case 0x3c8u: case 0x3c9u:
    case 0x3bau: case 0x3dau:
        return state;
    default:
        break;
    }
    if(m->ops->extension_data && m->ops->extension_data(m->board,r,a,port,index,(rg_u8)value))
        return state;
    return PAL_VGA_CONFIG_BLOCKED;
}

/* The board's existing pure row decoder is the authority for
 * prospective ordinary reach. No large register-image stack copy. */
int pal_vga_owner_map_needs_fence(PAL_VgaOwnerMap *m,const PAL_VgaAccessState *a,
                                 unsigned port,unsigned width,unsigned value)
{
    PAL_VgaRegisterState *r;
    rg_u8 *field=0,old;
    unsigned index,j;
    rg_offset start,first,last;
    PAL_VgaOwnerConfig next;
    int close=0;
    if(!m || !m->valid || !m->regs) return 0;
    r=m->regs;
    next=next_config(m,a,port,width,value);
    /* Starting a configuration episode always proves real closure,
     * including when no exposure was recorded. A release that will
     * refresh selectors gets fresh proof in its own callback. */
    if(next!=PAL_VGA_CONFIG_STABLE &&
       (m->config==PAL_VGA_CONFIG_STABLE || m->exposed)) return 1;
    if(!data_out(r,&port,width,&value,&index)) return 0;
    if(m->config==PAL_VGA_CONFIG_RESET && next==PAL_VGA_CONFIG_RESET &&
       port==0x3c5u && index==0u && (value&3u)==3u) return 1;
    if(!m->exposed || !m->coverage.store) return 0;
    if(port==0x3c5u && index>=2u && index<5u) field=&r->seq[index];
    else if(port==0x3cfu && index<9u) field=&r->gc[index];
    if(!field || *field==(rg_u8)value) return 0;
    old=*field; *field=(rg_u8)value;
    for(j=0;j<BLOCKS;++j) {
        if(!(m->exposed&(1UL<<j))) continue;
        start=APERTURE_START+(rg_offset)j*BLOCK_BYTES;
        if(!m->ops->rows(m->board,r,m->binding->capacity,start,start+BLOCK_BYTES-1UL,&first,&last) ||
           first>last || last>=m->binding->capacity/4UL) { close=1; break; }
    }
    *field=old;
    return close;
}
void pal_vga_owner_map_prepare(PAL_VgaOwnerMap *m,const PAL_VgaAccessState *a,
                               unsigned port,unsigned width,unsigned value)
{
    if(!m || !m->valid || !m->regs) return;
    m->config=next_config(m,a,port,width,value);
    /* Defensive: a pending config must never have direct exposure.
     * The platform proves closure BEFORE preparing the actual OUT. */
    if(!pal_vga_owner_map_ready(m) && m->exposed) {
        m->config=PAL_VGA_CONFIG_BLOCKED;
        pal_vga_coverage_forget(&m->coverage);
    }
}
int pal_vga_owner_map_ready(const PAL_VgaOwnerMap *m)
{
    return !m || m->config==PAL_VGA_CONFIG_STABLE;
}
void pal_vga_owner_map_closed(PAL_VgaOwnerMap *m)
{
    if(m) m->exposed=0;
}
int pal_vga_owner_map_choose(const PAL_VgaOwnerMap *m,PAL_VgaScratchShadow *s,
                              const RG_VideoStore *store)
{
    if(!m || !pal_vga_owner_map_ready(m)) {
        pal_vga_scratch_forget(s); return 0;
    }
    return pal_vga_coverage_choose(&m->coverage,s,store);
}

static int read_eq(const PAL_VgaOwnerReadIo *io,unsigned port,rg_u8 value)
{
    rg_u8 actual;
    return io && io->read && io->read(io->cookie,port,&actual) && actual==value;
}
static int read_byte(const PAL_VgaOwnerReadIo *io,unsigned port,rg_u8 *out)
{
    return io && io->read && io->read(io->cookie,port,out);
}
static void expand(PAL_VgaOwnerMap *m,const PAL_VgaOwnerReadIo *io,
                   const PAL_VgaAccessState *a,PAL_VgaScratchShadow *scratch,
                   unsigned port,int writing,rg_u8 value)
{
    PAL_VgaOwnerMapEvent result=PAL_VGA_OWNER_UNKNOWN;
    if(m->ops->extension)
        result=m->ops->extension(m->board,m->regs,a,io,port,writing,value);
    if(result==PAL_VGA_OWNER_CHANGED) mark(m,scratch);
    else if(result!=PAL_VGA_OWNER_UNCHANGED) lose(m,scratch);
}

/* Standard VGA observations only. All extension selectors and ports
 * pass through the board interface. The physical OUT already
 * completed; no write is synthesized here. */
static void observe_write(PAL_VgaOwnerMap *m,const PAL_VgaOwnerReadIo *io,
                 const PAL_VgaAccessState *a,PAL_VgaScratchShadow *scratch,
                 unsigned port,rg_u8 value)
{
    PAL_VgaRegisterState *r=m->regs;
    unsigned index,active=(r->misc&1u)?0x3d4u:0x3b4u;
    if(port==0x3c4u || port==0x3ceu || port==0x3b4u || port==0x3d4u) {
        if((port==0x3b4u || port==0x3d4u) && port!=active) {
            lose(m,scratch); return;
        }
        if(!read_eq(io,port,value)) { lose(m,scratch); return; }
        if(port==0x3c4u) r->seq_index=value;
        else if(port==0x3ceu) r->gc_index=value;
        else r->crtc_index=value;
        return;
    }
    switch(port) {
    case 0x3c5u:
        index=r->seq_index;
        if(!read_eq(io,port-1u,(rg_u8)index)) { lose(m,scratch); return; }
        if(index>=5u) break;
        if(!read_byte(io,port,&r->seq[index]) ||
           (index==0u && (r->seq[0]&3u)!=(value&3u)) ||
           (index==1u && m->config==PAL_VGA_CONFIG_RESET &&
            !(r->seq[1]&0x20u))) { lose(m,scratch); return; }
        mark(m,scratch); return;
    case 0x3cfu:
        index=r->gc_index;
        if(!read_eq(io,port-1u,(rg_u8)index)) { lose(m,scratch); return; }
        if(index>=9u) break;
        if(!read_byte(io,port,&r->gc[index])) { lose(m,scratch); return; }
        mark(m,scratch); return;
    case 0x3c2u:
        if(!read_byte(io,0x3ccu,&r->misc) || r->misc!=value ||
           !read_byte(io,(r->misc&1u)?0x3d4u:0x3b4u,&r->crtc_index)) {
            lose(m,scratch); return;
        }
        mark(m,scratch); return;
    case 0x3b5u: case 0x3d5u:
        if(port!=active+1u || !read_eq(io,active,r->crtc_index)) {
            lose(m,scratch); return;
        }
        if(r->crtc_index<25u) return;
        break;
    case 0x3c0u:
        if(!a || (a->known&(PAL_VGA_KNOWN_INDEX|PAL_VGA_KNOWN_AC))!=
           (PAL_VGA_KNOWN_INDEX|PAL_VGA_KNOWN_AC)) { lose(m,scratch); return; }
        if(!a->attr_data || (a->attr_index&31u)<=0x14u) return;
        break;
    case 0x3c6u: case 0x3c7u: case 0x3c8u: case 0x3c9u:
    case 0x3bau: case 0x3dau:
        return;
    default:
        break;
    }
    expand(m,io,a,scratch,port,1,value);
}
static void observe_read(PAL_VgaOwnerMap *m,const PAL_VgaOwnerReadIo *io,
                 const PAL_VgaAccessState *a,PAL_VgaScratchShadow *scratch,
                 unsigned port,rg_u8 value)
{
    const PAL_VgaRegisterState *r=m->regs;
    unsigned active=(r->misc&1u)?0x3d4u:0x3b4u;
    if((port==0x3ccu && value!=r->misc) ||
       (port==0x3c4u && value!=r->seq_index) ||
       (port==0x3c5u && r->seq_index<5u && value!=r->seq[r->seq_index]) ||
       (port==0x3ceu && value!=r->gc_index) ||
       (port==0x3cfu && r->gc_index<9u && value!=r->gc[r->gc_index]) ||
       (port==active && value!=r->crtc_index)) { lose(m,scratch); return; }
    if(port==active || (port==active+1u && r->crtc_index<25u) ||
       port==0x3ccu || port==0x3c4u ||
       (port==0x3c5u && r->seq_index<5u) ||
       port==0x3ceu || (port==0x3cfu && r->gc_index<9u)) return;
    switch(port) {
    case 0x3c1u:
        if(a && (a->known&PAL_VGA_KNOWN_INDEX) && (a->attr_index&31u)<=0x14u) return;
        break;
    case 0x3c0u: case 0x3c2u: case 0x3c3u:
    case 0x3c6u: case 0x3c7u: case 0x3c8u: case 0x3c9u: case 0x3cau:
    case 0x3bau: case 0x3dau:
        return;
    default: break;
    }
    expand(m,io,a,scratch,port,0,value);
}
/* Refresh all ordinary mapping/pipeline fields with only reversible
 * index selection. Always attempt restoration, even on a failed
 * intermediate selector or data read. No AC/DAC/status/VRAM access. */
static int refresh_group(const PAL_VgaOwnerReadIo *io,unsigned port,
                         rg_u8 saved,rg_u8 *data,unsigned count)
{
    unsigned i;
    int ok;
    if(!io || !io->select || !read_eq(io,port,saved)) return 0;
    for(i=0,ok=1;i<count && ok;++i)
        ok=io->select(io->cookie,port,(rg_u8)i) &&
           read_eq(io,port,(rg_u8)i) && read_byte(io,port+1u,data+i);
    if(!io->select(io->cookie,port,saved) || !read_eq(io,port,saved)) return 0;
    return ok;
}
static int refresh_standard(PAL_VgaOwnerMap *m,const PAL_VgaOwnerReadIo *io)
{
    PAL_VgaRegisterState *r=m->regs;
    return !m->exposed && m->ops->standard_reset &&
           read_eq(io,0x3ccu,r->misc) &&
           read_eq(io,(r->misc&1u)?0x3d4u:0x3b4u,r->crtc_index) &&
           refresh_group(io,0x3c4u,r->seq_index,r->seq,5u) &&
           (r->seq[0]&3u)==3u && (r->seq[1]&0x20u) &&
           refresh_group(io,0x3ceu,r->gc_index,r->gc,9u);
}
int pal_vga_owner_map_observe(PAL_VgaOwnerMap *m,const PAL_VgaOwnerReadIo *io,
                              const PAL_VgaAccessState *a,PAL_VgaScratchShadow *s,
                              unsigned port,int writing,rg_u8 value)
{
    if(!m || !m->valid) return 1;
    if(writing) observe_write(m,io,a,s,port,value);
    else observe_read(m,io,a,s,port,value);
    /* Trigger once, on actual checked release, not on the selector
     * half of an atomic word. An unsupported profile stays blocked. */
    if(m->valid && m->config==PAL_VGA_CONFIG_RESET && writing &&
       port==0x3c5u && m->regs->seq_index==0u && (m->regs->seq[0]&3u)==3u) {
        if(!refresh_standard(m,io)) { lose(m,s); return 0; }
        m->config=PAL_VGA_CONFIG_STABLE;
    }
    return 1;
}

/* Existing qualified mappings are monotone inside one CPU block.
 * Mark every intervening canonical row regardless of plane mask.
 * Never infer a bank scale from the chipset name. */
int pal_vga_owner_map_range(const PAL_VgaGuestProfile *p,
                  const PAL_VgaRegisterState *r,rg_offset cap,unsigned plane_page,
                  int routed_ok,rg_offset start,rg_offset end,
                  rg_offset *first,rg_offset *last)
{
    PAL_VgaMemAddress a,b;
    PAL_VgaCpuRoute x,y;
    if(!p || !r || !first || !last || cap!=p->capacity ||
       start>end || start/BLOCK_BYTES!=end/BLOCK_BYTES) return 0;
    if((r->seq[4]&14u)==6u) {
        if(!pal_vga_memory_sequential(r,cap,start,plane_page,&a) ||
           !pal_vga_memory_sequential(r,cap,end,plane_page,&b)) return 0;
        *first=a.address; *last=b.address;
    } else {
        if(!routed_ok || !pal_vga_guest_profile_route(p,r,cap,start,1,&x) ||
           !pal_vga_guest_profile_route(p,r,cap,end,1,&y)) return 0;
        *first=x.byte.address; *last=y.byte.address;
    }
    return *first<=*last;
}

/* Base VGA implementation: no board extension state or bank register.
 * The platform selects this qualified profile explicitly. */
static int base_binding(const PAL_VgaContextIo *b)
{
    return b && pal_vga_guest_profile(PAL_VGA_QUALIFIED_86BOX_IBM_256,b->capacity) &&
           !b->capture_extra && !b->restore_extra && !b->capture_planes && !b->restore_planes;
}
static int base_seed(void *state,const PAL_VgaContextImage *i)
{
    (void)state;
    return base_binding(i->binding) && !i->extra;
}
static int base_rows(const void *state,const PAL_VgaRegisterState *r,rg_offset cap,
                     rg_offset start,rg_offset end,rg_offset *first,rg_offset *last)
{
    (void)state;
    return pal_vga_owner_map_range(pal_vga_guest_profile(PAL_VGA_QUALIFIED_86BOX_IBM_256,cap),
                   r,cap,0,1,start,end,first,last);
}
static const PAL_VgaOwnerMapOps base_ops={base_seed,base_rows,0,1,0};
int pal_vga_owner_map_bind_ibm(PAL_VgaOwnerMap *m,const PAL_VgaContextIo *b)
{
    return base_binding(b) && pal_vga_owner_map_bind(m,b,&base_ops,0);
}
