/* SPDX-License-Identifier: Apache-2.0 */
#include "et4k_owner_map.h"
#include "et4k_memory.h"
#include "et4k_planes.h"
#include "vga_guest_profile.h"

#define BANK_PORT 0x3cdu
#define KEY_PORT 0x3bfu
static const rg_u8 setup_gc[9]={0,0,0,0,0,0,5,15,255};
static const rg_u8 text_gc[9]={0,0,0,0,0,0x10,0x0e,0,255};
enum { KEY_DISABLED_GRAPHICS=1, KEY_DISABLED_TEXT };
static int text_layout(const PAL_VgaRegisterState *r,const ET4K_OwnerMapState *s)
{
    return s->system_only && !s->regs.bank && r->misc==0x67 && r->seq[0]==3 &&
           !r->seq[1] && r->seq[2]==3 && !r->seq[3] && r->seq[4]==2;
}
static int setup_layout(const PAL_VgaRegisterState *r,const ET4K_OwnerMapState *s)
{
    return r->misc==0xe3u && r->seq[0]==3 && r->seq[1]==1 && r->seq[2]==15 &&
           !r->seq[3] && r->seq[4]==6 && (!s->regs.bank || s->regs.bank==0x11u);
}
static int key_start(const ET4K_OwnerMapState *s,const PAL_VgaRegisterState *r,
                     unsigned port,rg_u8 value)
{
    unsigned i;
    const rg_u8 *gc;
    if(port!=KEY_PORT) return 0;
    if(value==3u) return 1;
    if(value!=1u || !s->system_only || s->attr_stage!=2) return 0;
    if(s->text_verified && text_layout(r,s)) gc=text_gc;
    else if(s->setup_verified && setup_layout(r,s)) gc=setup_gc;
    else return 0;
    for(i=0;i<9u;++i) if(r->gc[i]!=gc[i]) return 0;
    return 1;
}

/* The caller may sample IOAS once between the two KEY writes.
 * Compare all Misc bits, not only the color/mono selection. */
static int key_read(const PAL_VgaRegisterState *r,unsigned port,rg_u8 value)
{
    return r && port==0x3ccu && value==r->misc;
}

/* Verify the owner's completed KEY transaction while pages are closed.
 * A mode-control read cannot establish whether extensions are locked. */
static int check_setup_controls(const ET4K_OwnerMapState *,const PAL_VgaRegisterState *,
                                const PAL_VgaOwnerReadIo *);
static int finish_key(void *cookie,const PAL_VgaRegisterState *r,
                      const PAL_VgaOwnerReadIo *io,unsigned port,rg_u8 value,unsigned read_seen)
{
    ET4K_OwnerMapState *s=cookie;
    rg_u8 misc,bank;
    if(!s) return 0;
    if(s->disable_pending) {
        static const rg_u8 indices[]={0,1,2,3,4,5,6,7,8};
        unsigned mode=s->disable_pending;
        const rg_u8 *gc=mode==KEY_DISABLED_TEXT?text_gc:setup_gc;
        s->disable_pending=0;
        if(!read_seen || port!=0x3d8u || value!=0x29u || !check_setup_controls(s,r,io) ||
           !pal_vga_owner_check_indices(io,0x3c4u,r->seq_index,indices+2,r->seq+2,3) ||
           !pal_vga_owner_check_indices(io,0x3ceu,r->gc_index,indices,gc,9)) return 0;
        s->disable_seen=(rg_u8)mode; s->key_seen=s->text_verified=s->setup_verified=s->attr_stage=0;
        return 1;
    }
    s->key_seen=(rg_u8)(s->regs.valid && r && io && io->read &&
           port==((r->misc&1u)?0x3d8u:0x3b8u) && value==0xa0u &&
           io->read(io->cookie,0x3ccu,&misc) && misc==r->misc &&
           io->read(io->cookie,BANK_PORT,&bank) && bank==s->regs.bank);
    if(s->key_seen) s->disable_seen=0;
    return s->key_seen;
}

static int seed(void *cookie,const PAL_VgaContextImage *i)
{
    ET4K_OwnerMapState *s=cookie;
    if(!s) return 0;
    s->key_seen=s->text_verified=s->setup_verified=s->cr31_seen=0;
    s->disable_pending=s->disable_seen=s->attr_stage=0;
    s->cr31=0;
    if(!et4k_context_seed_extra(i->binding,&s->regs,i->extra)) return 0;
    /* CR35 bit 6 enables alternate read-modify-write. The current
     * owner model requires ordinary VGA read and latch semantics. */
    if(s->regs.crtc32_37[3]&0x40u) {
        s->regs.valid=0;
        return 0;
    }
    return 1;
}
/* SR01 bit 5 blanks scanout. The odd/even text address decoder has
 * the same plane and row selection in either display state. */
static int text_clock(rg_u8 value)
{
    return value==0 || value==0x20u;
}
/* After KEY disable, admit only the layouts qualified for that
 * sequence. Each aperture block still needs the shared row checks. */
static int owner_decoder(const ET4K_OwnerMapState *s,const PAL_VgaRegisterState *r)
{
    if(s->disable_seen==KEY_DISABLED_TEXT) {
        if(!r || !s->system_only || s->regs.bank || r->misc!=0x67u ||
           r->seq[0]!=3 || r->seq[3]) return 0;
        return (text_clock(r->seq[1]) && r->seq[2]==3 && r->seq[4]==2 &&
                r->gc[5]==0x10 && r->gc[6]==0x0e) ||
               (!r->seq[1] && r->seq[2]==4 && r->seq[4]==7 && !r->gc[5] && r->gc[6]==4);
    }
    return !s->disable_seen || (r && r->misc==0xe3u && r->seq[0]==3 &&
           (r->seq[1]&~32u)==1 && r->seq[4]==6 && !(r->gc[5]&0x70u) &&
           (r->gc[6]&15u)==5 && (!s->regs.bank || s->regs.bank==0x11u));
}
static int rows(const void *cookie,const PAL_VgaRegisterState *r,
                 const PAL_VgaOwnerWrite *candidate,rg_offset cap,
                 rg_offset start,rg_offset end,rg_offset *first,rg_offset *last)
{
    const ET4K_OwnerMapState *s=cookie;
    const ET4K_ExtRegisters *e;
    ET4K_ExtRegisters prospective;
    PAL_VgaMemLocation a,b;
    if(!s || !r || !first || !last || !s->regs.valid || (s->regs.crtc32_37[4]&0x30u)) return 0;
    if(!owner_decoder(s,r)) return 0;
    e=&s->regs;
    if(candidate) {
        if(candidate->port!=BANK_PORT) return 0;
        prospective=*e;
        prospective.bank=candidate->value;
        e=&prospective;
    }
    if((r->seq[4]&14u)==14u && e->bank) {
        if(start>end || start/4096UL!=end/4096UL ||
           !et4k_memory_packed_location(r,e,cap,start,1,&a) ||
           !et4k_memory_packed_location(r,e,cap,end,1,&b) || a.row>b.row) return 0;
        *first=a.row; *last=b.row;
        return 1;
    }
    if((r->seq[4]&14u)==6u && !et4k_memory_bank_valid(cap,e->bank)) return 0;
    return pal_vga_owner_map_range(pal_vga_guest_profile(PAL_VGA_QUALIFIED_86BOX_ET4K_1024,cap),
                         r,cap,e->bank&15u,!e->bank,start,end,first,last);
}
/* One saved-byte lookup for data IN, prospective OUT (including
 * the low byte of an indexed word) and observed OUT. No access
 * to hardware and no inference from an inactive port pair. */
static int inventory_byte(const ET4K_ExtRegisters *e,const PAL_VgaRegisterState *r,
                          unsigned port,unsigned index,rg_u8 *prior)
{
    if(port==0x3c5u && (index==6u || index==7u))
        *prior=e->seq6_7[index-6u];
    else if(port==((r->misc&1u)?0x3d5u:0x3b5u) &&
            index>=0x32u && index<=0x37u)
        *prior=e->crtc32_37[index-0x32u];
    else return 0;
    return 1;
}
/* ET4000 data book pp. 131-134. Exclude translation ROM, tri-state
 * and 6845 compatibility. Require every bit including clocks unchanged. */
static int control_profile(const ET4K_ExtRegisters *e)
{
    return e->valid && !(e->crtc32_37[2]&0xb4u);
}
/* CR31 is outside the common restore inventory. On this selected
 * model the first owner IN is a sample, never a requested probe.
 * Reject a contradictory byte instead of silently refreshing it. */
static PAL_VgaOwnerMapEvent sample_cr31(ET4K_OwnerMapState *s,
                 const PAL_VgaRegisterState *r,const PAL_VgaOwnerReadIo *io,
                 unsigned port,rg_u8 value)
{
    rg_u8 misc,selector,bank;
    if(!control_profile(&s->regs))
        return PAL_VGA_OWNER_UNKNOWN;
    if(!io || !io->read || !io->read(io->cookie,0x3ccu,&misc) ||
       misc!=r->misc || !io->read(io->cookie,port-1u,&selector) ||
       selector!=0x31u || !io->read(io->cookie,BANK_PORT,&bank) ||
       bank!=s->regs.bank || (s->cr31_seen && s->cr31!=value))
        return PAL_VGA_OWNER_MISMATCH;
    s->cr31=value;
    s->cr31_seen=1;
    return PAL_VGA_OWNER_UNCHANGED;
}

/* Look up a verified prior byte before projecting any control OUT. */
static int control_prior(const ET4K_OwnerMapState *s,const PAL_VgaRegisterState *r,
                         unsigned port,unsigned index,rg_u8 *prior)
{
    if(index==0x3fu && port==0x3d5u && (r->misc&1u) &&
       (s->setup_verified || (s->text_verified && text_layout(r,s)))) {
        *prior=0;
        return 1;
    }
    if(index==0x31u && s->cr31_seen && port==((r->misc&1u)?0x3d5u:0x3b5u)) {
        *prior=s->cr31;
        return 1;
    }
    return inventory_byte(&s->regs,r,port,index,prior);
}
/* Observe the original data IN without selecting or rereading data.
 * The prior must come from a verified inventory or reset boundary.
 * AC16 requires separate phase handling and is deliberately absent. */
static PAL_VgaOwnerMapEvent inventory_read(const ET4K_OwnerMapState *s,
                  const PAL_VgaRegisterState *r,const PAL_VgaOwnerReadIo *io,
                  unsigned port,rg_u8 value)
{
    rg_u8 index=port==0x3c5u?r->seq_index:r->crtc_index;
    rg_u8 expected,misc,selector;
    if(!control_prior(s,r,port,index,&expected)) return PAL_VGA_OWNER_UNKNOWN;
    if(!io || !io->read || !io->read(io->cookie,0x3ccu,&misc) ||
       misc!=r->misc || !io->read(io->cookie,port-1u,&selector) ||
       selector!=index || value!=expected) return PAL_VGA_OWNER_MISMATCH;
    return PAL_VGA_OWNER_UNCHANGED;
}
static int repeat_prior(const void *cookie,const PAL_VgaRegisterState *r,
                        const PAL_VgaOwnerWrite *w,rg_u8 *prior)
{
    const ET4K_OwnerMapState *s=cookie;
    if(w->port==0x3c0u && (w->index==0x16u || w->index==0x17u) && w->value==0 &&
       !s->regs.attr16 && ((s->setup_verified && setup_layout(r,s)) ||
       (s->text_verified && text_layout(r,s))) &&
       (w->index==0x16u || s->attr_stage==1u)) {
        *prior=0;
        return 1;
    }
    return w->index==0x3fu && w->value==0 &&
           control_prior(cookie,r,w->port,w->index,prior);
}
static int control_write(const ET4K_OwnerMapState *s,unsigned index,rg_u8 prior,rg_u8 value)
{
    return !((value^prior)&~et4k_scanout_mask(index)) && control_profile(&s->regs);
}
static PAL_VgaOwnerMapEvent extension(void *cookie,const PAL_VgaRegisterState *r,
                  const PAL_VgaAccessState *a,const PAL_VgaOwnerReadIo *io,
                  unsigned port,int writing,rg_u8 value,rg_u8 *prior)
{
    ET4K_OwnerMapState *s=cookie;
    rg_u8 misc,selector,actual,bank,index;
    if(!s || !s->regs.valid || !r) return PAL_VGA_OWNER_UNKNOWN;
    if(writing && port==0x3c0u && a && a->attr_data) {
        PAL_VgaOwnerWrite w;
        w.port=port; w.index=a->attr_index; w.value=value;
        if(!repeat_prior(s,r,&w,prior)) return PAL_VGA_OWNER_UNKNOWN;
        if(!pal_vga_owner_attr_equals(io,r,a->attr_index,*prior) ||
           !io->read(io->cookie,BANK_PORT,&bank) || bank!=s->regs.bank)
            return PAL_VGA_OWNER_MISMATCH;
        s->attr_stage=(rg_u8)(a->attr_index==0x16u?1:2);
        return PAL_VGA_OWNER_UNCHANGED;
    }
    if(writing && key_start(s,r,port,value)) {
        s->disable_pending=(rg_u8)(value==1u?(s->text_verified?KEY_DISABLED_TEXT:KEY_DISABLED_GRAPHICS):0);
        return PAL_VGA_OWNER_PENDING;
    }
    /* In the measured state rely only on the retained bank and the
     * standard pipeline. An explicit owner enable exits this state. */
    if(s->disable_seen && (port!=BANK_PORT || (writing && value!=s->regs.bank)))
        return PAL_VGA_OWNER_UNKNOWN;
    if(!writing && port==((r->misc&1u)?0x3d5u:0x3b5u) && r->crtc_index==0x31u)
        return sample_cr31(s,r,io,port,value);
    if(!writing && port!=BANK_PORT)
        return inventory_read(s,r,io,port,value);
    /* The common observer has already processed any selector byte
     * of an OUTW. Verify the same effective index as the forecast. */
    index=port==0x3c5u?r->seq_index:r->crtc_index;
    if(writing && control_prior(s,r,port,index,prior)) {
        if(!control_write(s,index,*prior,value)) return PAL_VGA_OWNER_REFUSED_WRITE;
        if(!io || !io->read || !io->read(io->cookie,0x3ccu,&misc) ||
           misc!=r->misc || !io->read(io->cookie,port-1u,&selector) ||
           selector!=index || !io->read(io->cookie,port,&actual) ||
           !io->read(io->cookie,BANK_PORT,&bank) ||
           bank!=s->regs.bank) return PAL_VGA_OWNER_MISMATCH;
        /* Protected CR35 can ignore the low timing nibble. Accept
         * the documented masked result or the requested byte. CR11
         * itself is not continuously shadowed. Even
         * protected writes must request no unqualified bit changes. */
        if(actual!=value && !(index==0x35u &&
           actual==((value&0xf0u)|(*prior&0x0fu)))) return PAL_VGA_OWNER_MISMATCH;
        if(et4k_scanout_mask(index)) s->regs.crtc32_37[index-0x32u]=actual;
        return PAL_VGA_OWNER_UNCHANGED;
    }
    if(port!=BANK_PORT) return PAL_VGA_OWNER_UNKNOWN;
    if(!writing)
        return value==s->regs.bank?PAL_VGA_OWNER_UNCHANGED:PAL_VGA_OWNER_UNKNOWN;
    if(!io || !io->read || !io->read(io->cookie,port,&bank) ||
       (s->disable_seen && bank!=s->regs.bank))
        return PAL_VGA_OWNER_UNKNOWN;
    s->regs.bank=bank;
    return PAL_VGA_OWNER_CHANGED;
}
static int extension_data(const void *cookie,const PAL_VgaRegisterState *r,
                          const PAL_VgaAccessState *a,const PAL_VgaOwnerWrite *w)
{
    const ET4K_OwnerMapState *s=cookie;
    rg_u8 prior;
    (void)a;
    /* rows() refuses non-bank projections, forcing a fence before
     * the prefix or repeated control OUT with pages exposed. */
    if(!s || !r || !w) return 0;
    if(s->disable_seen)
        return key_start(s,r,w->port,w->value) || (w->port==BANK_PORT && w->value==s->regs.bank);
    if(w->port==0x3c0u)
        return repeat_prior(s,r,w,&prior);
    return w->port==BANK_PORT || key_start(s,r,w->port,w->value) ||
           (control_prior(s,r,w->port,w->index,&prior) && control_write(s,w->index,prior,w->value));
}
/* Measured on the 1 MiB 86Box AX profile in modes 03 and 12. */
static const PAL_VgaOwnerWrite setup_writes[]={
    {0x3c5,0,1}, {0x3c5,1,1}, {0x3c5,2,15}, {0x3c5,3,0}, {0x3c5,4,6},
    {0x3c2,0,0xe3}, {0x3d5,0x34,8}, {0x3d5,0x31,0},
    {0x3c5,6,0}, {0x3c5,7,0xfc}, {0x3c5,0,3}
};
static int reset_entry(const void *cookie,const PAL_VgaRegisterState *r,
                          const PAL_VgaAccessState *a)
{
    const ET4K_OwnerMapState *s=cookie;
    unsigned phases=PAL_VGA_KNOWN_MISC|PAL_VGA_KNOWN_INDEX|PAL_VGA_KNOWN_AC;
    return s && s->key_seen && control_profile(&s->regs) && r->seq[0]==3 &&
           !(r->seq[1]&0x20u) && a && a->color_io && a->attr_data && !a->attr_index &&
           (a->known&phases)==phases &&
           s->regs.crtc32_37[2]==8 && !s->regs.seq6_7[0] && s->regs.seq6_7[1]==0xfcu &&
           !s->regs.attr16;
}
static int port_equals(const PAL_VgaOwnerReadIo *io,unsigned port,rg_u8 expected)
{
    rg_u8 actual;
    return io->read(io->cookie,port,&actual) && actual==expected;
}
static int check_setup_controls(const ET4K_OwnerMapState *s,const PAL_VgaRegisterState *r,
                                const PAL_VgaOwnerReadIo *io)
{
    static const rg_u8 ci[]={0x31,0x32,0x33,0x34,0x35,0x36,0x37,0x3f};
    static const rg_u8 si[]={0,1,6,7};
    rg_u8 cr[8],sr[4];
    unsigned i;
    cr[0]=cr[7]=0;
    for(i=0;i<6u;++i) cr[i+1u]=s->regs.crtc32_37[i];
    sr[0]=3; sr[1]=r->seq[1]; sr[2]=0; sr[3]=0xfc;
    if(!io || !io->read || !io->select || !port_equals(io,0x3cc,r->misc) ||
       !port_equals(io,BANK_PORT,s->regs.bank) ||
       !pal_vga_owner_check_indices(io,0x3d4,r->crtc_index,ci,cr,8) ||
       !pal_vga_owner_check_indices(io,0x3c4,r->seq_index,si,sr,4) ||
       (s->cr31_seen && s->cr31)) return 0;
    return 1;
}
static int verify_reset(void *cookie,const PAL_VgaRegisterState *r,
                        const PAL_VgaOwnerReadIo *io,int release)
{
    ET4K_OwnerMapState *s=cookie;
    s->attr_stage=s->text_verified=s->setup_verified=s->key_seen=0;
    if(!check_setup_controls(s,r,io)) return 0;
    s->cr31_seen=1; s->cr31=0;
    s->setup_verified=(rg_u8)release;
    return 1;
}
static int verify_text_reset(void *cookie,const PAL_VgaRegisterState *r,
                             const PAL_VgaOwnerReadIo *io,int release)
{
    ET4K_OwnerMapState *s=cookie;
    static const rg_u8 memory_index=4,planar=6;
    if(!verify_reset(s,r,io,release) || (!release &&
       !pal_vga_owner_check_indices(io,0x3c4u,r->seq_index,&memory_index,&planar,1))) return 0;
    s->setup_verified=0;
    s->text_verified=(rg_u8)release;
    return 1;
}
static const PAL_VgaOwnerWrite text_writes[]={
    {0x3c5,0,1}, {0x3c5,1,0}, {0x3c5,2,3}, {0x3c5,3,0}, {0x3c5,4,2},
    {0x3c2,0,0x67}, {0x3d5,0x34,8}, {0x3d5,0x31,0},
    {0x3c5,6,0}, {0x3c5,7,0xfc}, {0x3c5,0,3}
};
static const PAL_VgaResetProfile *select_reset(const void *cookie,const PAL_VgaRegisterState *r,
                                              const PAL_VgaAccessState *a)
{
    const ET4K_OwnerMapState *s=cookie;
    static const PAL_VgaResetProfile graphics={
        setup_writes,sizeof(setup_writes)/sizeof(setup_writes[0]),verify_reset
    };
    static const PAL_VgaResetProfile text={
        text_writes,sizeof(text_writes)/sizeof(text_writes[0]),verify_text_reset
    };
    if(!reset_entry(s,r,a)) return 0;
    if((r->misc==0x67u && !s->regs.bank) || (r->misc==0xe3u && s->regs.bank==0x11u))
        return &graphics;
    if(s->system_only && r->misc==0xe3u && !s->regs.bank && r->seq[1]==1u && r->seq[4]==6u)
        return &text;
    return 0;
}

static int byte(const void *cookie,const PAL_VgaRegisterState *r,rg_offset cap,
                  rg_offset physical,int writing,PAL_VgaMemAddress *address)
{
    const ET4K_OwnerMapState *s=cookie;
    PAL_VgaCpuRoute route;
    PAL_VgaMemLocation loc;
    if(!s || !s->regs.valid || (s->regs.crtc32_37[4]&0x30u)) return 0;
    if(!owner_decoder(s,r)) return 0;
    if(et4k_memory_sequential(r,&s->regs,cap,physical,writing,address)) return 1;
    if(s->regs.bank) {
        if(!et4k_memory_packed_location(r,&s->regs,cap,physical,writing,&loc)) return 0;
        address->address=loc.row;
        address->read_plane=loc.read_plane;
        address->write_planes=loc.write_candidates;
        return 1;
    }
    if(!pal_vga_guest_profile_route(
          pal_vga_guest_profile(PAL_VGA_QUALIFIED_86BOX_ET4K_1024,cap),
          r,cap,physical,writing,&route)) return 0;
    *address=route.byte;
    return 1;
}
static int snapshot(const void *cookie,const PAL_VgaContextIo *b,
                   const PAL_VgaLatchScratch *scratch,PAL_VgaLatchImage *latches)
{
    const ET4K_OwnerMapState *s=cookie;
    /* The restored epoch established KEY; unobserved extension
     * or reset activity invalidates the owner map. No KEY write. */
    return s && s->regs.valid && !s->disable_seen && et4k_snapshot_latches(b->io,b->capacity,1,
                                      s->regs.bank,scratch,latches);
}
/* Decode the specific ready-epoch B800 text refusal without touching
 * hardware. Compare the cached values with the measured post-font
 * text state. The first differing byte and all mismatch bits fit on
 * the lab card. Other layouts keep the generic diagnostic. */
static unsigned long text_row_diagnostic(const void *cookie,const PAL_VgaRegisterState *r,
                                         rg_offset start,unsigned row_failure)
{
    const ET4K_OwnerMapState *s=cookie;
    static const rg_u8 expected[]={2,3,0,0,0x67,3,0x10,0x0e};
    rg_u8 observed[8];
    unsigned i,first=0,mask=0;
    if(!s || !s->system_only || !r || start!=0xb8000UL ||
       (r->seq[4]&14u)!=2u || !(r->gc[5]&0x10u) || (r->gc[6]&15u)!=0x0e)
        return 0;
    if(!s->regs.valid || (s->regs.crtc32_37[4]&0x30u))
        return 0x010000UL|((unsigned long)s->regs.crtc32_37[4]<<8)|s->regs.valid;
    if(s->disable_seen!=KEY_DISABLED_TEXT)
        return 0x020000UL|((unsigned long)s->disable_seen<<8)|s->regs.bank;
    if(s->regs.bank) return 0x030000UL|((unsigned long)s->regs.bank<<8)|r->misc;
    observed[0]=r->seq[4]; observed[1]=r->seq[2]; observed[2]=r->seq[1];
    observed[3]=r->seq[3]; observed[4]=r->misc; observed[5]=r->seq[0];
    observed[6]=r->gc[5]; observed[7]=r->gc[6];
    for(i=0;i<8u;++i) {
        if(observed[i]!=expected[i] && !(i==2u && text_clock(observed[i]))) {
            if(!mask) first=i;
            mask|=1u<<i;
        }
    }
    if(mask) return ((0x08UL+first)<<16)|((unsigned long)observed[first]<<8)|mask;
    return 0x040000UL|row_failure; /* Exact row projection that refused. */
}
static const PAL_VgaOwnerMapOps ops={seed,rows,extension,0,extension_data,byte,snapshot,1,1,key_read,finish_key,select_reset,repeat_prior,text_row_diagnostic};
int et4k_owner_map_bind(PAL_VgaOwnerMap *m,ET4K_OwnerMapState *s,
                         const ET4K_ContextIo *b)
{
    return s && b && b->ensure_key && b->base.capture_extra && b->base.restore_extra &&
           b->base.capture_planes && b->base.restore_planes && pal_vga_guest_profile(PAL_VGA_QUALIFIED_86BOX_ET4K_1024,b->base.capacity) &&
           pal_vga_owner_map_bind(m,&b->base,&ops,s);
}
