/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_context.h"
#include <string.h>
#include <limits.h>

void pal_vga_scratch_reset(PAL_VgaScratchShadow *s,rg_offset address)
{
    if(s) {
        memset(s,0,sizeof(*s));
        s->address=address;
    }
}
void pal_vga_scratch_forget(PAL_VgaScratchShadow *s)
{
    if(s) s->known=0;
}
void pal_vga_scratch_observe(PAL_VgaScratchShadow *s,rg_offset address,
                             unsigned affected,unsigned known,const rg_u8 value[4])
{
    unsigned p;
    if(!s) return;
    if((affected&~15u) || (known&~affected) || (known && !value)) {
        s->known=0; return;
    }
    if(address!=s->address) return;
    s->known=(s->known&~affected)|known;
    for(p=0;p<4u;++p)
        if(known&(1u<<p)) s->bytes[p]=value[p];
}
int pal_vga_scratch_from_store(PAL_VgaScratchShadow *s,const RG_VideoStore *store,
                               rg_offset address)
{
    unsigned p;
    rg_offset size;
    if(!s) return 0;
    pal_vga_scratch_reset(s,address);
    if(!store || !store->read || !store->capacity ||
       store->capacity%PAL_VGA_MEMORY_BYTES) return 0;
    size=store->capacity/4UL;
    if(address>=size) return 0;
    for(p=0;p<4u;++p)
        if(!store->read(store->cookie,p*size+address,s->bytes+p,1u)) return 0;
    s->known=15u;
    return 1;
}

static int valid(const PAL_VgaContextIo *b,const PAL_VgaContextImage *s,
                 const rg_u8 *buf,unsigned n)
{
#if UINT_MAX > 65535UL
    if(n>65535UL) return 0;
#endif
    if(!b || !b->io || !b->io->ports.in_port || !b->io->ports.out_port ||
       !b->io->read || !b->io->write || !s || !s->store ||
       !s->store->read || !s->store->write || s->store->capacity!=b->capacity ||
       !buf || n<2u || !b->capacity || b->capacity%PAL_VGA_MEMORY_BYTES ||
       b->capacity>16UL*PAL_VGA_MEMORY_BYTES) return 0;
    if(b->capture_extra || b->restore_extra || b->capture_planes || b->restore_planes)
        return b->capture_extra && b->restore_extra && b->capture_planes &&
               b->restore_planes && s->extra;
    return b->capacity==PAL_VGA_MEMORY_BYTES && !s->extra;
}

/* Only SEQ selector/clock access; preserves hidden AC/DAC and latches.
 * Require running sequencer and verify every indexed selection. */
static int clock_set(const PAL_VgaPaletteIo *io,rg_u8 value)
{
    rg_u8 idx=io->in_port(io->cookie,0x3c4u);
    int ok;
    io->out_port(io->cookie,0x3c4u,0);
    ok=io->in_port(io->cookie,0x3c4u)==0 &&
       (io->in_port(io->cookie,0x3c5u)&3u)==3u;
    if(ok) {
        io->out_port(io->cookie,0x3c4u,1);
        ok=io->in_port(io->cookie,0x3c4u)==1;
        if(ok) {
            io->out_port(io->cookie,0x3c5u,value);
            ok=io->in_port(io->cookie,0x3c5u)==value;
        }
    }
    io->out_port(io->cookie,0x3c4u,idx);
    return ok && io->in_port(io->cookie,0x3c4u)==idx;
}

int pal_vga_context_capture(const PAL_VgaContextIo *b,PAL_VgaContextImage *s,
                             const PAL_VgaAccessState *access,
                             const PAL_VgaScratchShadow *scratch,rg_u8 *buf,unsigned n)
{
    PAL_VgaLatchScratch known;
    int ok;
    if(!s) return 0;
    s->valid=0; s->latches.valid=0;
    if(!valid(b,s,buf,n) || !pal_vga_access_ready(access) ||
       !scratch || scratch->known!=15u || scratch->address>=b->capacity/4UL) return 0;
    known.address=scratch->address;
    memcpy(known.original,scratch->bytes,4u);
    s->access=*access;
    s->scratch_address=known.address;
    s->binding=b;

    /* Must save access phases before an extension inventory reads
     * input status; preserve original visible/blank state in regs. */
    if(!pal_vga_access_capture(&b->io->ports,&s->access,&s->regs)) return 0;
    if(!clock_set(&b->io->ports,(rg_u8)(s->regs.seq[1]|0x20u))) return 0;
    if(b->capture_extra && !b->capture_extra(b->cookie,s->extra)) return 0;
    if(b->capture_planes)
        ok=b->capture_planes(b->cookie,s->store,buf,n,&known,&s->latches);
    else ok=pal_vga_capture_planes(b->io,s->store,buf,n,&known,&s->latches);
    if(!ok || !s->latches.valid) { s->latches.valid=0; return 0; }
    s->valid=1;
    return 1;
}

/* A second read-only plane pass compares the entire backing with
 * unchanged hardware before restore is allowed to write any VRAM.
 * In particular, a silent alias in a backing provider must not turn
 * the very first restore into destructive replay of a bad seed. */
typedef struct InitialVerify {
    const RG_VideoStore *target;
    rg_u8 *buf;
    unsigned n;
} InitialVerify;
static int verify_initial_write(void *cookie,rg_offset off,const rg_u8 *src,unsigned n)
{
    InitialVerify *v=cookie;
    return n && n<=v->n && v->target->read(v->target->cookie,off,v->buf,n) &&
           !memcmp(src,v->buf,n);
}
static int initial_planes(const PAL_VgaContextIo *b,const RG_VideoStore *s,
                          rg_u8 *buf,unsigned n)
{
    if(b->capture_planes) return b->capture_planes(b->cookie,s,buf,n,0,0);
    return pal_vga_capture_planes(b->io,s,buf,n,0,0);
}
int pal_vga_context_capture_initial(const PAL_VgaContextIo *b,PAL_VgaContextImage *s,
                                      rg_offset addr,rg_u8 *buf,unsigned n)
{
    PAL_VgaScratchShadow evidence;
    InitialVerify v;
    RG_VideoStore compare;
    /* Reject before touching ports or invalidating an existing image. */
    if(!s || s->valid || s->binding!=b || !valid(b,s,buf,n) ||
       addr>=b->capacity/4UL) return 0;
    s->regs.valid=0; s->latches.valid=0;
    pal_vga_access_invalidate(&s->access);
    if(!pal_vga_register_capture(&b->io->ports,&s->regs) ||
       !pal_vga_access_seed(&s->access,&s->regs) ||
       !clock_set(&b->io->ports,(rg_u8)(s->regs.seq[1]|0x20u)))
        goto failed;
    if(b->capture_extra && !b->capture_extra(b->cookie,s->extra)) goto failed;
    /* Do NOT try to preserve the unknown pre-boot latches by writing
     * them to scratch whose original content is unknown. First read
     * all real VRAM, using the established memory-only capture path. */
    if(!initial_planes(b,s->store,buf,n)) goto failed;
    v.target=s->store; v.n=n/2u; v.buf=buf+v.n;
    compare.cookie=&v; compare.capacity=s->store->capacity;
    compare.read=0; compare.write=verify_initial_write;
    if(!initial_planes(b,&compare,buf,v.n) ||
       !pal_vga_scratch_from_store(&evidence,s->store,addr)) goto failed;
    /* Deliberately choose a reproducible target: each latch receives
     * the corresponding real plane byte at the saved scratch row.
     * This does NOT describe the current physical latches; restore
     * reconstructs it before any client can observe/use them. */
    memcpy(s->latches.bytes,evidence.bytes,4u);
    s->scratch_address=addr;
    s->latches.valid=1; s->valid=1;
    return 1;
failed:
    s->regs.valid=0; s->latches.valid=0;
    pal_vga_access_invalidate(&s->access);
    return 0;
}

int pal_vga_context_restore(const PAL_VgaContextIo *b,const PAL_VgaContextImage *s,
                             PAL_VgaRegisterState *verification,
                             PAL_VgaScratchShadow *scratch,rg_u8 *buf,unsigned n)
{
    PAL_VgaScratchShadow known;
    int ok;
    if(!scratch) return 0;
    pal_vga_scratch_forget(scratch);
    if(!valid(b,s,buf,n) || !s->valid || s->binding!=b || !s->regs.valid ||
       !s->latches.valid || !pal_vga_access_ready(&s->access) ||
       s->access.attr_index!=s->regs.attr_index ||
       s->access.color_io!=(s->regs.misc&1u) ||
       !verification || verification==&s->regs ||
       !pal_vga_scratch_from_store(&known,s->store,s->scratch_address)) return 0;

    if(!pal_vga_register_restore(&b->io->ports,&s->regs,1,verification)) return 0;
    if(b->restore_extra && !b->restore_extra(b->cookie,s->extra)) return 0;
    if(b->restore_planes)
        ok=b->restore_planes(b->cookie,s->store,buf,n,s->scratch_address,&s->latches);
    else ok=pal_vga_restore_planes(b->io,s->store,buf,n,s->scratch_address,&s->latches);
    if(!ok || !pal_vga_access_replay(&b->io->ports,&s->access,&s->regs)) return 0;
    /* No aperture or status access beyond this point. */
    if(!clock_set(&b->io->ports,s->regs.seq[1])) {
        (void)clock_set(&b->io->ports,(rg_u8)(s->regs.seq[1]|0x20u));
        return 0;
    }
    *scratch=known;
    return 1;
}
