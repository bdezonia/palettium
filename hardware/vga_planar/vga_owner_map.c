/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_owner_map.h"
#include <string.h>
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
int pal_vga_owner_map_bind_live(PAL_VgaOwnerMap *m,const PAL_VgaLiveIo *live)
{
    if(!m || !m->binding || m->live || m->valid || !live ||
       live->planes!=m->binding->io || !live->ready || !live->byte) return 0;
    m->live=live;
    return 1;
}
void pal_vga_owner_map_clear(PAL_VgaOwnerMap *m)
{
    if(!m) return;
    m->sequence_read_seen=0; m->reset_step=0; m->active_reset=0;
    m->valid=0; m->ever_exposed=0; m->exposed=0; m->row_failure=0; m->regs=0;
    m->config=PAL_VGA_CONFIG_STABLE;
    memset(&m->loss,0,sizeof(m->loss));
    memset(&m->blocked_write,0,sizeof(m->blocked_write));
    m->blocked_prior=0; m->attr_repeat_pending=0;
    pal_vga_coverage_forget(&m->coverage);
}
PAL_VgaSeedResult pal_vga_owner_map_seed(PAL_VgaOwnerMap *m,const PAL_VgaContextImage *i,
                                           PAL_VgaRegisterState *regs)
{
    if(!m) return PAL_VGA_SEED_UNBOUND;
    pal_vga_owner_map_clear(m);
    if(!m->binding || !m->ops || !m->ops->seed || !m->ops->rows)
        return PAL_VGA_SEED_UNBOUND;
    if(!i || i->binding!=m->binding || !i->valid || !i->regs.valid)
        return PAL_VGA_SEED_IMAGE;
    if(!i->store || i->store->capacity!=m->binding->capacity)
        return PAL_VGA_SEED_STORE;
    if(!regs || regs==&i->regs) return PAL_VGA_SEED_SHADOW;
    if(!m->ops->seed(m->board,i)) return PAL_VGA_SEED_BOARD;
    if(!pal_vga_coverage_begin(&m->coverage,i->store)) return PAL_VGA_SEED_COVERAGE;
    *regs=i->regs; m->regs=regs; m->valid=1;
    return PAL_VGA_SEED_OK;
}
PAL_VgaEpochStatus pal_vga_owner_map_epoch_status(const PAL_VgaOwnerMap *m)
{
    if(!m) return PAL_VGA_EPOCH_ABSENT;
    if(!m->binding || !m->ops || !m->ops->rows) return PAL_VGA_EPOCH_UNBOUND;
    if(!m->regs) return PAL_VGA_EPOCH_NO_SHADOW;
    if(!m->regs->valid) return PAL_VGA_EPOCH_INVALID_SHADOW;
    if(!m->valid) return PAL_VGA_EPOCH_INVALID;
    if(!m->coverage.store) return PAL_VGA_EPOCH_NO_STORE;
    if(m->coverage.store->capacity!=m->binding->capacity) return PAL_VGA_EPOCH_CAPACITY;
    return PAL_VGA_EPOCH_READY;
}

/* Monotone union of all potentially writable rows of exposed blocks. */
static void lose(PAL_VgaOwnerMap *m,PAL_VgaScratchShadow *scratch,PAL_VgaOwnerLossReason reason)
{
    if(!m->loss.reason) m->loss.reason=reason;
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
/* Build a candidate union in a small local ledger, never in the
 * live backing epoch. The projection is the same for page admission,
 * prospective mapping changes and actual readback. */
static PAL_VgaOwnerAdmission project(const PAL_VgaOwnerMap *m,unsigned long mask,
                           const PAL_VgaOwnerWrite *candidate,const PAL_VgaScratchShadow *scratch,
                           PAL_VgaScratchCoverage *next,int *touches,unsigned *row_failure)
{
    rg_offset start,first,last,addr,limit;
    unsigned j;
    int rows;
    if(!pal_vga_owner_map_ready(m)) return PAL_VGA_ADMIT_BLOCKED;
    if(pal_vga_owner_map_epoch_status(m)!=PAL_VGA_EPOCH_READY)
        return PAL_VGA_ADMIT_UNPROVEN;
    *next=m->coverage;
    *touches=0;
    for(j=0;j<BLOCKS;++j) {
        if(!(mask&(1UL<<j))) continue;
        start=APERTURE_START+(rg_offset)j*BLOCK_BYTES;
        rows=m->ops->rows(m->board,m->regs,candidate,m->binding->capacity,
                         start,start+BLOCK_BYTES-1UL,&first,&last);
        if(rows==PAL_VGA_ROWS_EMPTY) continue;
        if(rows!=PAL_VGA_ROWS_INTERVAL || !pal_vga_coverage_mark(next,first,last)) {
            if(row_failure) *row_failure=((unsigned)(start/BLOCK_BYTES)<<8) |
                (rows==PAL_VGA_ROWS_INTERVAL?2u:1u);
            return PAL_VGA_ADMIT_UNPROVEN;
        }
        if(scratch && scratch->address>=first && scratch->address<=last) *touches=1;
    }
    limit=next->store->capacity/4UL;
    /* An exact tracked row is stronger than the coarse backing
     * ledger. It remains usable even if EVERY group is dirty,
     * provided no candidate CPU block can write that exact row. */
    if(scratch && scratch->known==15u && scratch->address<limit && !*touches)
        return PAL_VGA_ADMIT_DIRECT;
    for(addr=0;addr<limit;addr+=PAL_VGA_ROW_GROUP)
        if(pal_vga_coverage_clean(next,addr)) return PAL_VGA_ADMIT_DIRECT;
    return PAL_VGA_ADMIT_MEDIATE;
}
static void commit(PAL_VgaOwnerMap *m,const PAL_VgaScratchCoverage *next,
                   PAL_VgaScratchShadow *scratch,int touches)
{
    m->coverage=*next;
    if(scratch && (touches || scratch->address>=m->binding->capacity/4UL ||
                   (scratch->known!=15u &&
                    !pal_vga_coverage_clean(&m->coverage,scratch->address))))
        pal_vga_scratch_forget(scratch);
}
PAL_VgaOwnerAdmission pal_vga_owner_map_preview(const PAL_VgaOwnerMap *m,rg_offset start,
                                                const PAL_VgaScratchShadow *scratch)
{
    PAL_VgaScratchCoverage next;
    int touches;
    if(!pal_vga_owner_map_ready(m)) return PAL_VGA_ADMIT_BLOCKED;
    if(!m || start<APERTURE_START || start>=APERTURE_END || start%BLOCK_BYTES)
        return PAL_VGA_ADMIT_UNPROVEN;
    return project(m,m->exposed|(1UL<<(unsigned)((start-APERTURE_START)/BLOCK_BYTES)),
                   0,scratch,&next,&touches,0);
}
PAL_VgaOwnerAdmission pal_vga_owner_map_expose(PAL_VgaOwnerMap *m,rg_offset start,
                                               PAL_VgaScratchShadow *scratch)
{
    PAL_VgaScratchCoverage next;
    PAL_VgaOwnerAdmission result;
    unsigned long mask;
    int touches;
    if(m) m->row_failure=0;
    if(!pal_vga_owner_map_ready(m)) return PAL_VGA_ADMIT_BLOCKED;
    if(!m || start<APERTURE_START || start>=APERTURE_END || start%BLOCK_BYTES)
        return PAL_VGA_ADMIT_UNPROVEN;
    mask=m->exposed|(1UL<<(unsigned)((start-APERTURE_START)/BLOCK_BYTES));
    result=project(m,mask,0,scratch,&next,&touches,&m->row_failure);
    if(result==PAL_VGA_ADMIT_DIRECT) {
        commit(m,&next,scratch,touches);
        m->ever_exposed=1; m->exposed=mask;
    }
    return result;
}
/* Normalize an atomic indexed word without replaying two actual
 * OUTs. For a scalar data OUT use the last observed selector. */
static int data_out(const PAL_VgaRegisterState *r,const PAL_VgaAccessState *a,
                    unsigned port,unsigned width,
                    unsigned value,PAL_VgaOwnerWrite *w)
{
    unsigned index=0;
    if(width==2u) {
        if(port!=0x3c4u && port!=0x3ceu && port!=0x3b4u && port!=0x3d4u)
            return 0;
        index=value&255u; value=(value>>8)&255u; ++port;
    } else if(width==1u) {
        switch(port) {
        case 0x3c0u:
            index=255u;
            if(a && a->attr_data && a->color_io==(r->misc&1u) &&
               (a->known&(PAL_VGA_KNOWN_AC|PAL_VGA_KNOWN_INDEX|PAL_VGA_KNOWN_MISC))==
                         (PAL_VGA_KNOWN_AC|PAL_VGA_KNOWN_INDEX|PAL_VGA_KNOWN_MISC))
                index=a->attr_index;
            break;
        case 0x3c5u: index=r->seq_index; break;
        case 0x3cfu: index=r->gc_index; break;
        case 0x3b5u: case 0x3d5u: index=r->crtc_index; break;
        default: break;
        }
    } else return 0;
    w->port=port; w->index=index; w->value=(rg_u8)value;
    return 1;
}

/* Decide what kind of transition a known write can begin. Unknown
 * extension configuration is not a recoverable reset. Merely
 * selecting a register has no memory/configuration effect. */
static PAL_VgaOwnerConfig next_config(const PAL_VgaOwnerMap *m,
                  const PAL_VgaAccessState *a,const PAL_VgaOwnerWrite *w,int *extension,
                  const PAL_VgaResetProfile **profile)
{
    const PAL_VgaRegisterState *r=m->regs;
    unsigned port=w->port,index=w->index,value=w->value;
    unsigned active=(r->misc&1u)?0x3d4u:0x3b4u;
    PAL_VgaOwnerConfig state=m->config;
    *extension=0; *profile=0;
    if(state==PAL_VGA_CONFIG_BLOCKED || state==PAL_VGA_CONFIG_SEQUENCE ||
       state==PAL_VGA_CONFIG_PROFILE_RESET) return state;
    switch(port) {
    case 0x3c5u:
        if(index==0u) {
            if(value==1u && state==PAL_VGA_CONFIG_STABLE && m->ops->select_reset) {
                *profile=m->ops->select_reset(m->board,r,a);
                if(*profile) return (*profile)->writes && (*profile)->count && (*profile)->verify ?
                    PAL_VGA_CONFIG_PROFILE_RESET:PAL_VGA_CONFIG_BLOCKED;
            }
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
        if(port==(active^0x60u)+1u && m->ops->inactive_crtc_writes)
            return state;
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
    if(m->ops->extension_data && m->ops->extension_data(m->board,r,a,w)) {
        *extension=1;
        return state;
    }
    return PAL_VGA_CONFIG_BLOCKED;
}

/* Predict the effects on all currently mapped blocks, including
 * board-local bank changes. A non-direct candidate is handled by
 * closing the old mappings BEFORE forwarding the port operation.
 * Use only a single temporary standard register byte, not a full
 * palette image, and the board's own pure hypothetical decoder. */
int pal_vga_owner_map_needs_fence(PAL_VgaOwnerMap *m,const PAL_VgaAccessState *a,
                                 const PAL_VgaScratchShadow *scratch,unsigned port,unsigned width,unsigned value)
{
    PAL_VgaOwnerWrite w;
    PAL_VgaScratchCoverage candidate;
    PAL_VgaRegisterState *r;
    PAL_VgaOwnerConfig next;
    PAL_VgaOwnerAdmission result;
    rg_u8 *field=0,old;
    const PAL_VgaResetProfile *profile;
    int ext,touches;
    if(!m || !m->valid || !m->regs) return 0;
    r=m->regs;
    if(!data_out(r,a,port,width,value,&w)) return 1;
    /* Keep the pre-OUT fence for inactive data (including OUTW).
     * An unexpected decode could otherwise touch a live layout. */
    if(w.port==((r->misc&1u)?0x3b5u:0x3d5u)) return 1;
    next=next_config(m,a,&w,&ext,&profile);
    if(next!=PAL_VGA_CONFIG_STABLE &&
       (m->config==PAL_VGA_CONFIG_STABLE || m->exposed)) return 1;
    if((next==PAL_VGA_CONFIG_RESET || next==PAL_VGA_CONFIG_PROFILE_RESET) &&
       w.port==0x3c5u && w.index==0u && (w.value&3u)==3u) return 1;
    if(!m->exposed) return 0;
    if(m->ops->repeat_prior && m->ops->repeat_prior(m->board,r,&w,&old)) return 1;
    if(ext) return project(m,m->exposed,&w,scratch,&candidate,&touches,0)!=PAL_VGA_ADMIT_DIRECT;
    if(w.port==0x3c5u && w.index>=2u && w.index<5u) field=&r->seq[w.index];
    else if(w.port==0x3cfu && w.index<9u) field=&r->gc[w.index];
    if(!field || *field==w.value) return 0;
    old=*field; *field=w.value;
    result=project(m,m->exposed,0,scratch,&candidate,&touches,0);
    *field=old;
    return result!=PAL_VGA_ADMIT_DIRECT;
}
static int read_eq(const PAL_VgaOwnerReadIo *io,unsigned port,rg_u8 value)
{
    rg_u8 actual;
    return io && io->read && io->read(io->cookie,port,&actual) && actual==value;
}
int pal_vga_owner_check_indices(const PAL_VgaOwnerReadIo *io,unsigned port,rg_u8 saved,
                         const rg_u8 *indices,const rg_u8 *expected,unsigned count)
{
    unsigned i;
    int ok=io && io->select && indices && expected && count && read_eq(io,port,saved);
    if(!ok) return 0;
    if(count==1u && saved==indices[0]) return read_eq(io,port+1u,expected[0]);
    for(i=0;i<count && ok;++i)
        ok=io->select(io->cookie,port,indices[i]) && read_eq(io,port,indices[i]) &&
           read_eq(io,port+1u,expected[i]);
    return io->select(io->cookie,port,saved) && read_eq(io,port,saved) && ok;
}
int pal_vga_owner_attr_equals(const PAL_VgaOwnerReadIo *io,const PAL_VgaRegisterState *r,
                              rg_u8 index,rg_u8 expected)
{
    rg_u8 selector;
    return read_eq(io,0x3ccu,r->misc) && io->read(io->cookie,0x3c0u,&selector) &&
           (selector&63u)==index && read_eq(io,0x3c1u,expected);
}

static int check_repeat_prior(const PAL_VgaRegisterState *r,const PAL_VgaOwnerReadIo *io,
                              const PAL_VgaOwnerWrite *w,rg_u8 prior)
{
    rg_u8 saved,index=(rg_u8)w->index;
    if(w->port==0x3c0u) return pal_vga_owner_attr_equals(io,r,index,prior);
    if(w->port==0x3c5u) saved=r->seq_index;
    else if(w->port==0x3cfu) saved=r->gc_index;
    else if(w->port==((r->misc&1u)?0x3d5u:0x3b5u)) saved=r->crtc_index;
    else return 0;
    return pal_vga_owner_check_indices(io,w->port-1u,saved,&index,&prior,1);
}
void pal_vga_owner_map_prepare_io(PAL_VgaOwnerMap *m,const PAL_VgaAccessState *a,
                               unsigned port,unsigned width,unsigned value,const PAL_VgaOwnerReadIo *io,
                               PAL_VgaScratchShadow *scratch)
{
    PAL_VgaOwnerWrite w;
    const PAL_VgaResetProfile *profile;
    int ext;
    if(!m || !m->valid || !m->regs) return;
    m->attr_repeat_pending=0;
    if(data_out(m->regs,a,port,width,value,&w)) {
        PAL_VgaOwnerConfig next=next_config(m,a,&w,&ext,&profile);
        rg_u8 prior;
        if(next==PAL_VGA_CONFIG_STABLE && m->ops->repeat_prior &&
           m->ops->repeat_prior(m->board,m->regs,&w,&prior)) {
            m->config=PAL_VGA_CONFIG_BLOCKED;
            if(m->exposed || !check_repeat_prior(m->regs,io,&w,prior)) {
                /* Preserve the physical prior failure even if the owner's
                 * subsequent OUT masks it. Old backing cannot be used. */
                m->loss.port=w.port; m->loss.index=(rg_u8)w.index;
                m->loss.writing=1; m->loss.value=w.value; m->loss.prior=prior;
                lose(m,scratch,PAL_VGA_LOSS_CONTRADICTION);
                return;
            }
            if(w.port==0x3c0u) m->attr_repeat_pending=(rg_u8)w.index;
        }
        if(next==PAL_VGA_CONFIG_PROFILE_RESET && m->config==PAL_VGA_CONFIG_STABLE) {
            /* Set the gate before reversible selector access. */
            m->config=next;
            m->active_reset=profile;
            m->reset_step=0;
            if(m->exposed || !m->active_reset->verify(m->board,m->regs,io,0))
                next=PAL_VGA_CONFIG_BLOCKED;
        }
        if(next==PAL_VGA_CONFIG_BLOCKED && m->config!=PAL_VGA_CONFIG_BLOCKED &&
           (w.port==0x3c2u || (w.port==0x3c5u && w.index<2u))) {
            m->blocked_write=w;
            m->blocked_prior=w.port==0x3c2u?m->regs->misc:m->regs->seq[w.index];
        }
        m->config=next;
    } else m->config=PAL_VGA_CONFIG_BLOCKED;
    /* Defensive: a pending config must never have direct exposure.
     * The platform proves closure BEFORE preparing the actual OUT. */
    if(!pal_vga_owner_map_ready(m) && m->exposed) {
        m->config=PAL_VGA_CONFIG_BLOCKED;
        pal_vga_coverage_forget(&m->coverage);
    }
}
void pal_vga_owner_map_prepare(PAL_VgaOwnerMap *m,const PAL_VgaAccessState *a,
                               unsigned port,unsigned width,unsigned value)
{
    pal_vga_owner_map_prepare_io(m,a,port,width,value,0,0);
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

static int read_byte(const PAL_VgaOwnerReadIo *io,unsigned port,rg_u8 *out)
{
    return io && io->read && io->read(io->cookie,port,out);
}
static int expand(PAL_VgaOwnerMap *m,const PAL_VgaOwnerReadIo *io,
                   const PAL_VgaAccessState *a,PAL_VgaScratchShadow *scratch,
                   unsigned port,int writing,rg_u8 value)
{
    PAL_VgaOwnerMapEvent result=PAL_VGA_OWNER_UNKNOWN;
    if(m->ops->extension)
        result=m->ops->extension(m->board,m->regs,a,io,port,writing,value,&m->loss.prior);
    if(result==PAL_VGA_OWNER_PENDING && writing && !m->exposed &&
       m->config==PAL_VGA_CONFIG_STABLE && m->ops->finish_sequence) {
        m->sequence_read_seen=0;
        m->config=PAL_VGA_CONFIG_SEQUENCE;
        return 0;
    }
    if(result==PAL_VGA_OWNER_CHANGED) return 1;
    if(writing && result==PAL_VGA_OWNER_REFUSED_WRITE)
        lose(m,scratch,PAL_VGA_LOSS_INDEXED_WRITE);
    else if(result==PAL_VGA_OWNER_MISMATCH)
        lose(m,scratch,PAL_VGA_LOSS_CONTRADICTION);
    else if(result!=PAL_VGA_OWNER_UNCHANGED) lose(m,scratch,PAL_VGA_LOSS_EXTENSION);
    return 0;
}

/* Standard VGA observations only. All extension selectors and ports
 * pass through the board interface. The physical OUT already
 * completed; no write is synthesized here. */
static int observe_write(PAL_VgaOwnerMap *m,const PAL_VgaOwnerReadIo *io,
                 const PAL_VgaAccessState *a,PAL_VgaScratchShadow *scratch,
                 unsigned port,rg_u8 value)
{
    PAL_VgaRegisterState *r=m->regs;
    unsigned index,active=(r->misc&1u)?0x3d4u:0x3b4u;
    rg_u8 previous;
    if(port==(active^0x60u) || port==(active^0x60u)+1u) {
        /* The bus has already issued the original byte or word.
         * Never select a register or replay data on the active pair. */
        if(!m->ops->inactive_crtc_writes)
            lose(m,scratch,PAL_VGA_LOSS_INACTIVE_WRITE);
        else if(!read_eq(io,0x3ccu,r->misc) ||
                !read_eq(io,active,r->crtc_index))
            lose(m,scratch,PAL_VGA_LOSS_CONTRADICTION);
        return 0;
    }
    if(port==0x3c4u || port==0x3ceu || port==active) {
        if(!read_eq(io,port,value)) { lose(m,scratch,PAL_VGA_LOSS_SELECTOR); return 0; }
        if(port==0x3c4u) r->seq_index=value;
        else if(port==0x3ceu) r->gc_index=value;
        else r->crtc_index=value;
        return 0;
    }
    switch(port) {
    case 0x3c5u:
        index=r->seq_index;
        if(!read_eq(io,port-1u,(rg_u8)index)) { lose(m,scratch,PAL_VGA_LOSS_SELECTOR); return 0; }
        if(index>=5u) break;
        previous=r->seq[index];
        if(!read_byte(io,port,&r->seq[index])) {
            if(index<2u) m->config=PAL_VGA_CONFIG_BLOCKED;
            lose(m,scratch,PAL_VGA_LOSS_READBACK); return 0;
        }
        /* Actual configuration may differ from a safe request.
         * Unknown clock/reset effects are not just new row reach. */
        if((index==0u && (r->seq[0]&3u)!=(value&3u)) ||
           (index==1u && ((m->config==PAL_VGA_CONFIG_RESET && !(r->seq[1]&0x20u)) ||
                (m->config==PAL_VGA_CONFIG_STABLE && ((previous^r->seq[1])&~0x20u))))) {
            m->config=PAL_VGA_CONFIG_BLOCKED;
            lose(m,scratch,PAL_VGA_LOSS_CONFIGURATION); return 0;
        }
        return 1;
    case 0x3cfu:
        index=r->gc_index;
        if(!read_eq(io,port-1u,(rg_u8)index)) { lose(m,scratch,PAL_VGA_LOSS_SELECTOR); return 0; }
        if(index>=9u) break;
        if(!read_byte(io,port,&r->gc[index])) { lose(m,scratch,PAL_VGA_LOSS_READBACK); return 0; }
        return 1;
    case 0x3c2u:
        if(!read_byte(io,0x3ccu,&r->misc) || r->misc!=value ||
           !read_byte(io,(r->misc&1u)?0x3d4u:0x3b4u,&r->crtc_index)) {
            m->config=PAL_VGA_CONFIG_BLOCKED;
            lose(m,scratch,PAL_VGA_LOSS_CONFIGURATION); return 0;
        }
        return 1;
    case 0x3b5u: case 0x3d5u:
        if(port!=active+1u || !read_eq(io,active,r->crtc_index)) {
            lose(m,scratch,PAL_VGA_LOSS_SELECTOR); return 0;
        }
        if(r->crtc_index<25u) return 0;
        break;
    case 0x3c0u:
        if(!a || (a->known&(PAL_VGA_KNOWN_INDEX|PAL_VGA_KNOWN_AC))!=
           (PAL_VGA_KNOWN_INDEX|PAL_VGA_KNOWN_AC)) { lose(m,scratch,PAL_VGA_LOSS_ACCESS_PHASE); return 0; }
        if(!a->attr_data || (a->attr_index&31u)<=0x14u) return 0;
        if(m->exposed || !pal_vga_owner_map_ready(m) || m->attr_repeat_pending!=a->attr_index) {
            lose(m,scratch,PAL_VGA_LOSS_EXTENSION); return 0;
        }
        break;
    case 0x3c6u: case 0x3c7u: case 0x3c8u: case 0x3c9u:
    case 0x3bau: case 0x3dau:
        return 0;
    default:
        break;
    }
    return expand(m,io,a,scratch,port,1,value);
}
static int observe_read(PAL_VgaOwnerMap *m,const PAL_VgaOwnerReadIo *io,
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
       (port==active && value!=r->crtc_index)) { lose(m,scratch,PAL_VGA_LOSS_CONTRADICTION); return 0; }
    if(port==active || (port==active+1u && r->crtc_index<25u) ||
       port==0x3ccu || port==0x3c4u ||
       (port==0x3c5u && r->seq_index<5u) ||
       port==0x3ceu || (port==0x3cfu && r->gc_index<9u)) return 0;
    if(m->ops->passive_crtc_reads &&
       ((port==(active^0x60u) || port==(active^0x60u)+1u) ||
        (port==active+1u && r->crtc_index==0x22u))) {
        /* Verify that the passive-read interpretation really uses
         * current IOAS and, for CR22, the actual current selector.
         * These approved register readbacks have no aperture effect.
         * A contradiction must still discard owner provenance. */
        if(!read_eq(io,0x3ccu,r->misc) ||
           (port==active+1u && !read_eq(io,active,r->crtc_index)))
            lose(m,scratch,PAL_VGA_LOSS_CONTRADICTION);
        return 0;
    }
    switch(port) {
    case 0x3c1u:
        if(a && (a->known&PAL_VGA_KNOWN_INDEX) && (a->attr_index&31u)<=0x14u) return 0;
        break;
    case 0x3c0u: case 0x3c2u: case 0x3c3u:
    case 0x3c6u: case 0x3c7u: case 0x3c8u: case 0x3c9u: case 0x3cau:
    case 0x3bau: case 0x3dau:
        return 0;
    default: break;
    }
    return expand(m,io,a,scratch,port,0,value);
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
/* Only data OUTs advance the profile. A selector can be selected twice
 * around an ordinary data IN. Keep hidden AC/DAC and unrelated I/O out
 * of a reset whose side effects were qualified for a specific sequence. */
static int profile_event(PAL_VgaOwnerMap *m,unsigned port,int writing,rg_u8 value)
{
    const PAL_VgaOwnerWrite *expected=&m->active_reset->writes[m->reset_step];
    unsigned index=0;
    if(writing && (port==0x3c4u || port==0x3d4u || port==0x3b4u || port==0x3ceu))
        return port+1u==expected->port && value==expected->index;
    if(!writing && port==0x3ccu) return value==m->regs->misc;
    if(port==0x3c5u) index=m->regs->seq_index;
    else if(port==0x3d5u || port==0x3b5u) index=m->regs->crtc_index;
    if(port!=expected->port || index!=expected->index || value!=expected->value)
        return 0;
    if(!writing) return port==0x3d5u || port==0x3b5u;
    if(port==0x3c5u && index<5u && m->regs->seq[index]!=value) return 0;
    ++m->reset_step;
    return 1;
}

/* Compare the actual standard pipeline with the observed shadow. A
 * selector or data mismatch never publishes a partially refreshed map. */
static int profile_standard(const PAL_VgaRegisterState *r,const PAL_VgaOwnerReadIo *io)
{
    rg_u8 data[9];
    return refresh_group(io,0x3c4u,r->seq_index,data,5) &&
           !memcmp(data,r->seq,5) && refresh_group(io,0x3ceu,r->gc_index,data,9) &&
           !memcmp(data,r->gc,9);
}

PAL_VgaOwnerObservation pal_vga_owner_map_observe(PAL_VgaOwnerMap *m,
                              const PAL_VgaOwnerReadIo *io,
                              const PAL_VgaAccessState *a,PAL_VgaScratchShadow *s,
                              unsigned port,int writing,rg_u8 value)
{
    PAL_VgaScratchCoverage next;
    int changed,touches;
    if(!m) return PAL_VGA_OBSERVE_OK;
    if(!m->valid) return m->exposed?PAL_VGA_OBSERVE_CLOSE:PAL_VGA_OBSERVE_OK;
    if(!writing || port!=0x3c0u) m->attr_repeat_pending=0;
    /* Preserve the effective selector BEFORE observation can update
     * it. A reason of NONE means the payload is not loss evidence. */
    m->loss.port=port;
    m->loss.writing=(rg_u8)(writing!=0);
    m->loss.value=value;
    m->loss.index=255u;
    if(port==0x3c5u) m->loss.index=m->regs->seq_index;
    else if(port==0x3cfu) m->loss.index=m->regs->gc_index;
    else if(port==0x3b5u || port==0x3d5u) m->loss.index=m->regs->crtc_index;
    else if((port==0x3c0u || port==0x3c1u) && a) m->loss.index=a->attr_index;
    if(m->config==PAL_VGA_CONFIG_SEQUENCE) {
        /* An approved intermediate read consumes the original IN
         * exactly once. It cannot complete the sequence or remap. */
        if(!writing && !m->exposed && !m->sequence_read_seen &&
           m->ops->sequence_read && m->ops->sequence_read(m->regs,port,value)) {
            m->sequence_read_seen=1;
            return PAL_VGA_OBSERVE_OK;
        }
        if(writing && !m->exposed && m->ops->finish_sequence &&
           m->ops->finish_sequence(m->board,m->regs,io,port,value,m->sequence_read_seen))
            m->config=PAL_VGA_CONFIG_STABLE;
        else lose(m,s,PAL_VGA_LOSS_SEQUENCE);
        return m->exposed?PAL_VGA_OBSERVE_CLOSE:PAL_VGA_OBSERVE_OK;
    }
    changed=writing?observe_write(m,io,a,s,port,value):observe_read(m,io,a,s,port,value);
    m->attr_repeat_pending=0;
    if(m->valid && m->config==PAL_VGA_CONFIG_PROFILE_RESET) {
        if(m->exposed || !profile_event(m,port,writing,value))
            lose(m,s,PAL_VGA_LOSS_SEQUENCE);
        else if(m->reset_step==m->active_reset->count) {
            if(!profile_standard(m->regs,io) || !m->active_reset->verify(m->board,m->regs,io,1))
                lose(m,s,PAL_VGA_LOSS_REFRESH);
            else m->config=PAL_VGA_CONFIG_STABLE;
        }
    }
    /* A contradiction may indicate prior unobserved writes; it has
     * already invalidated that history. Do not let old pages escape
     * with an unproved decoder. A checked but different post-OUT
     * value is distinct: no guest memory access can interleave the
     * OUT/readback/closure, so retain the old ledger if we close. */
    if(m->exposed) {
        if(!m->valid || !pal_vga_owner_map_ready(m)) return PAL_VGA_OBSERVE_CLOSE;
        if(changed) {
            if(project(m,m->exposed,0,s,&next,&touches,0)!=PAL_VGA_ADMIT_DIRECT)
                return PAL_VGA_OBSERVE_CLOSE;
            commit(m,&next,s,touches);
        }
    }
    /* Trigger once, on actual checked release, not on the selector
     * half of an atomic word. An unsupported profile stays blocked. */
    if(m->valid && m->config==PAL_VGA_CONFIG_RESET && writing &&
       port==0x3c5u && m->regs->seq_index==0u && (m->regs->seq[0]&3u)==3u) {
        if(!refresh_standard(m,io)) { lose(m,s,PAL_VGA_LOSS_REFRESH); return PAL_VGA_OBSERVE_FAULT; }
        m->config=PAL_VGA_CONFIG_STABLE;
    }
    return PAL_VGA_OBSERVE_OK;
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
    rg_offset base,limit;
    int sequential,empty;
    if(!p || !r || !first || !last || cap!=p->capacity ||
       start<APERTURE_START || end>=APERTURE_END ||
       start>end || start/BLOCK_BYTES!=end/BLOCK_BYTES) return PAL_VGA_ROWS_UNKNOWN;
    /* The page hook describes the entire A000-BFFF reservation, not
     * just the active VGA window. Qualify the actual layout first,
     * then permit an empty footprint for an inactive block. In
     * particular a mismatched SEQ/GC configuration is NOT empty. */
    sequential=(r->seq[4]&14u)==6u;
    if((r->gc[6]&12u)==4u) { base=0xa0000UL; limit=0xb0000UL; }
    else if((r->gc[6]&12u)==12u) { base=0xb8000UL; limit=0xc0000UL; }
    else return PAL_VGA_ROWS_UNKNOWN;
    empty=end<base || start>=limit;
    if(empty) { start=base; end=base+BLOCK_BYTES-1UL; }
    if(sequential) {
        if(!pal_vga_memory_sequential(r,cap,start,plane_page,&a) ||
           !pal_vga_memory_sequential(r,cap,end,plane_page,&b)) return PAL_VGA_ROWS_UNKNOWN;
        *first=a.address; *last=b.address;
    } else {
        if(!routed_ok || !pal_vga_guest_profile_route(p,r,cap,start,1,&x) ||
           !pal_vga_guest_profile_route(p,r,cap,end,1,&y)) return PAL_VGA_ROWS_UNKNOWN;
        *first=x.byte.address; *last=y.byte.address;
    }
    if(*first>*last) return PAL_VGA_ROWS_UNKNOWN;
    return empty?PAL_VGA_ROWS_EMPTY:PAL_VGA_ROWS_INTERVAL;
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
static int base_rows(const void *state,const PAL_VgaRegisterState *r,
                     const PAL_VgaOwnerWrite *candidate,rg_offset cap,
                     rg_offset start,rg_offset end,rg_offset *first,rg_offset *last)
{
    (void)state;
    if(candidate) return PAL_VGA_ROWS_UNKNOWN;
    return pal_vga_owner_map_range(pal_vga_guest_profile(PAL_VGA_QUALIFIED_86BOX_IBM_256,cap),
                   r,cap,0,1,start,end,first,last);
}
static int base_byte(const void *state,const PAL_VgaRegisterState *r,rg_offset cap,
                       rg_offset physical,int writing,PAL_VgaMemAddress *address)
{
    PAL_VgaCpuRoute route;
    (void)state;
    if(pal_vga_memory_sequential(r,cap,physical,0,address)) return 1;
    if(!pal_vga_guest_profile_route(
          pal_vga_guest_profile(PAL_VGA_QUALIFIED_86BOX_IBM_256,cap),
          r,cap,physical,writing,&route)) return 0;
    *address=route.byte;
    return 1;
}
static int base_snapshot(const void *state,const PAL_VgaContextIo *binding,
                       const PAL_VgaLatchScratch *scratch,PAL_VgaLatchImage *latches)
{
    (void)state;
    return pal_vga_snapshot_banked_latches(binding->io,0,scratch,latches);
}
static const PAL_VgaOwnerMapOps base_ops={base_seed,base_rows,0,1,0,base_byte,base_snapshot,1,1,0,0,0,0,0};
int pal_vga_owner_map_bind_ibm(PAL_VgaOwnerMap *m,const PAL_VgaContextIo *b)
{
    return base_binding(b) && pal_vga_owner_map_bind(m,b,&base_ops,0);
}

static int live_address(const PAL_VgaOwnerMap *m,rg_offset physical,
                         unsigned writing,PAL_VgaMemAddress *a)
{
    return m && m->valid && pal_vga_owner_map_ready(m) && m->regs &&
           m->binding && m->binding->io && m->ops && m->ops->byte &&
           m->coverage.store && m->coverage.store->capacity==m->binding->capacity &&
           physical>=APERTURE_START && physical<APERTURE_END && writing<=1u &&
           (m->live ? (m->live->planes==m->binding->io &&
                      m->live->ready(m->live->cookie,physical,writing)) :
                      (physical<0xb0000UL &&
                       (writing?m->binding->io->write!=0:m->binding->io->read!=0))) &&
           m->ops->byte(m->board,m->regs,m->binding->capacity,physical,writing!=0,a) &&
           a->address<m->binding->capacity/4UL && a->read_plane<4u && !(a->write_planes&~15u);
}
int pal_vga_owner_byte_ready(const PAL_VgaOwnerMap *m,rg_offset physical,unsigned writing)
{
    PAL_VgaMemAddress address;
    return live_address(m,physical,writing,&address);
}
static PAL_VgaLiveResult live_fault(PAL_VgaOwnerMap *m,PAL_VgaScratchShadow *s)
{
    pal_vga_owner_map_clear(m);
    pal_vga_scratch_forget(s);
    return PAL_VGA_LIVE_FAULT;
}
static int actual_byte(const PAL_VgaOwnerMap *m,rg_offset physical,unsigned writing,
                       rg_u8 *data)
{
    const PAL_VgaPlaneIo *io=m->binding->io;
    unsigned off;
    if(m->live) return m->live->byte(m->live->cookie,physical,writing,data);
    if(physical<APERTURE_START || physical>=0xb0000UL) return 0;
    off=(unsigned)(physical-APERTURE_START);
    return writing?io->write(io->ports.cookie,off,data,1u):
                   io->read(io->ports.cookie,off,data,1u);
}
static PAL_VgaLiveResult live_byte(PAL_VgaOwnerMap *m,PAL_VgaScratchShadow *s,
                   rg_offset physical,unsigned writing,rg_u8 *value,
                   PAL_VgaLiveGuard guard,void *cookie)
{
    PAL_VgaMemAddress address;
    PAL_VgaWriteEffect effect;
    PAL_VgaLatchScratch scratch;
    PAL_VgaLatchImage latches;
    PAL_VgaScratchShadow next;
    rg_u8 data;
    if(!s || !value || !live_address(m,physical,writing,&address) || m->exposed)
        return PAL_VGA_LIVE_REFUSED;
    /* Choose an untouched row only if the existing exact witness was
     * forgotten. Once established it remains authoritative even
     * when its group becomes dirty via precise writes. */
    next=*s;
    if(next.known!=15u && !pal_vga_owner_map_choose(m,&next,m->coverage.store))
        return PAL_VGA_LIVE_REFUSED;
    if(next.address>=m->binding->capacity/4UL) return PAL_VGA_LIVE_REFUSED;
    data=writing?*value:0;
    if(writing) {
        if(!pal_vga_memory_effect(m->regs,&address,0,data,&effect))
            return PAL_VGA_LIVE_REFUSED;
        if(address.address==next.address && effect.affected!=effect.known) {
            if(!m->ops->snapshot) return PAL_VGA_LIVE_REFUSED;
            scratch.address=next.address;
            memcpy(scratch.original,next.bytes,4u);
            if(!m->ops->snapshot(m->board,m->binding,&scratch,&latches) ||
               !latches.valid ||
               !pal_vga_memory_effect(m->regs,&address,&latches,data,&effect) ||
               effect.affected!=effect.known)
                return live_fault(m,s);
        }
        /* A bounded latch snapshot may itself have used the bus.
         * Revalidate instruction authority AFTER exact repair/replay,
         * before the actual guest byte. No hardware in this guard. */
        if(guard && !guard(cookie)) return live_fault(m,s);
        /* Exactly one original-mapping guest write. No destination
         * preread; even a no-plane-mask write is actually forwarded.
         * Record possible writes before the bus attempt. */
        if(effect.affected && !pal_vga_coverage_mark(&m->coverage,address.address,address.address))
            return live_fault(m,s);
        m->ever_exposed=1;
        if(!actual_byte(m,physical,1u,&data)) return live_fault(m,s);
        pal_vga_scratch_observe(&next,address.address,effect.affected,effect.known,effect.bytes);
        if(next.known!=15u) return live_fault(m,s);
    } else {
        /* A real read returns the byte and loads actual hardware
         * latches. No synthetic read from the old private backing. */
        if((guard && !guard(cookie)) ||
           !actual_byte(m,physical,0u,&data)) return live_fault(m,s);
        *value=data;
    }
    *s=next;
    return PAL_VGA_LIVE_DONE;
}

PAL_VgaLiveResult pal_vga_owner_byte(PAL_VgaOwnerMap *m,PAL_VgaScratchShadow *s,
                                      rg_offset physical,unsigned writing,rg_u8 *value)
{
    return live_byte(m,s,physical,writing,value,0,0);
}
PAL_VgaLiveResult pal_vga_owner_byte_guarded(PAL_VgaOwnerMap *m,PAL_VgaScratchShadow *s,
                   rg_offset physical,unsigned writing,rg_u8 *value,
                   PAL_VgaLiveGuard guard,void *cookie)
{
    if(!guard) return PAL_VGA_LIVE_REFUSED;
    return live_byte(m,s,physical,writing,value,guard,cookie);
}
