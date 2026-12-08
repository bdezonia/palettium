#include "s3trio.h"
#include <string.h>

/* Register definitions from S3 DB014-B, March 1995, chapters 11,15,17.
 * Do not write extension registers until the original Trio64 ID matches.
 */
static rg_u8 indexed_read(const S3TrioPort *io,unsigned port,unsigned index)
{
    rg_u8 old=io->in_port(io->cookie,port),v;
    io->out_port(io->cookie,port,(rg_u8)index);
    v=io->in_port(io->cookie,port+1u);
    io->out_port(io->cookie,port,old);
    return v;
}
static void indexed_write(const S3TrioPort *io,unsigned port,unsigned index,rg_u8 v)
{
    rg_u8 old=io->in_port(io->cookie,port);
    io->out_port(io->cookie,port,(rg_u8)index);
    io->out_port(io->cookie,port+1u,v);
    io->out_port(io->cookie,port,old);
}
rg_offset s3trio_memory_size(rg_u8 config)
{
    switch(config&0xe0u) {
    case 0x00u: return 4194304UL;
    case 0x80u: return 2097152UL;
    case 0xc0u: return 1048576UL;
    default: return 0;
    }
}
int s3trio_identify(const S3TrioPort *io,S3TrioIdentity *id)
{
    unsigned p;
    if(!id) return 0;
    memset(id,0,sizeof(*id));
    if(!io || !io->in_port || !io->out_port) return 0;
    p=(io->in_port(io->cookie,0x3ccu)&1u)?0x3d4u:0x3b4u;
    id->crtc=p;
    id->chip=indexed_read(io,p,0x30u);
    id->id_hi=indexed_read(io,p,0x2du);
    id->id_lo=indexed_read(io,p,0x2eu);
    id->revision=indexed_read(io,p,0x2fu);
    id->config=indexed_read(io,p,0x36u);
    if((id->chip&0xf0u)!=0xe0u || id->id_hi!=0x88u ||
       id->id_lo!=0x11u || id->revision>=0x40u) return 0;
    id->reported_bytes=s3trio_memory_size(id->config);
    return id->reported_bytes!=0;
}
static rg_u8 cr_read(S3TrioState *s,unsigned index)
{
    return indexed_read(&s->io,s->id.crtc,index);
}
static void cr_write(S3TrioState *s,unsigned index,rg_u8 v)
{
    indexed_write(&s->io,s->id.crtc,index,v);
}
static void read_layout(S3TrioState *s,S3TrioLayout *l)
{
    l->misc=s->io.in_port(s->io.cookie,0x3ccu);
    l->cr40=cr_read(s,0x40); l->cr50=cr_read(s,0x50);
    l->cr01=cr_read(s,0x01); l->cr07=cr_read(s,0x07);
    l->cr12=cr_read(s,0x12); l->cr13=cr_read(s,0x13);
    l->cr31=cr_read(s,0x31); l->cr35=cr_read(s,0x35);
    l->cr3a=cr_read(s,0x3a); l->cr43=cr_read(s,0x43);
    l->cr51=cr_read(s,0x51); l->cr53=cr_read(s,0x53);
    l->cr58=cr_read(s,0x58); l->cr5e=cr_read(s,0x5e);
    l->cr67=cr_read(s,0x67); l->cr6a=cr_read(s,0x6a);
    l->cr0c=cr_read(s,0x0cu); l->cr0d=cr_read(s,0x0du);
    l->cr69=cr_read(s,0x69u);
    l->seq2=indexed_read(&s->io,0x3c4u,2u);
    l->seq4=indexed_read(&s->io,0x3c4u,4u);
    l->gc0=indexed_read(&s->io,0x3ceu,0u);
    l->gc1=indexed_read(&s->io,0x3ceu,1u);
    l->gc3=indexed_read(&s->io,0x3ceu,3u);
    l->gc4=indexed_read(&s->io,0x3ceu,4u);
    l->gc8=indexed_read(&s->io,0x3ceu,8u);
    l->gc5=indexed_read(&s->io,0x3ceu,5u);
    l->gc6=indexed_read(&s->io,0x3ceu,6u);
    l->height=1u+l->cr12+((l->cr07&2u)<<7)+
        ((l->cr07&0x40u)<<3)+((l->cr5e&2u)<<9);
    /* CR51[5:4] extend offset; CR43[2] is legacy bit 8. */
    l->stride=8u*(l->cr13+((l->cr51&0x30u)<<4)+
        ((l->cr51&0x30u)?0u:((l->cr43&4u)<<6)));
}
static int init(void *ctx)
{
    S3TrioState *s=(S3TrioState *)ctx;
    if(!s || s->active || s->mode_attempted || !s->io.mem_read ||
       !s->io.mem_write || !s->io.set_mode || !s->io.restore ||
       (s->bank_scheme!=S3TRIO_BANK_CR6A &&
        s->bank_scheme!=S3TRIO_BANK_LEGACY)) return 0;
    s->stage=1;
    memset(&s->layout,0,sizeof(s->layout));
    memset(&s->engine,0,sizeof(s->engine));
    return s3trio_identify(&s->io,&s->id);
}
static int program_layout(S3TrioState *s)
{
    S3TrioLayout *l=&s->layout;
    s->stage=3;
    if(!s3trio_identify(&s->io,&s->id)) return 0;
    /* Acquire extension access for the entire exclusive DOS mode session.
     * BIOS restore owns register reset, not an invented mode snapshot. */
    cr_write(s,0x38,0x48); cr_write(s,0x39,0xa0);
    if((cr_read(s,0x38)&0xccu)!=0x48u ||
       (cr_read(s,0x39)&0xe0u)!=0xa0u) return 0;
    read_layout(s,l);
    /* Strict initial mode: enhanced packed mapping, 8bpp DAC, A000
     * window, no linear/MMIO overlay, 640-byte pitch and VGA timing.
     * If a ROM differs, keep the snapshot and refuse aperture access. */
    if(l->cr01!=79u || l->height!=480u || l->stride!=640u ||
       !(l->cr31&8u) || !(l->cr3a&0x10u) ||
       (l->cr67&0xf0u)>0x10u || (l->gc6&0x0du)!=5u ||
       (l->cr53&0x10u) || (l->cr58&0x10u)) return 0;
    s->stage=4;
    /* Start both CPU bank schemes at bank zero. Set CR6A to zero here, then use only CR35/CR51
     * for legacy bank writes (CR6A readback may alias them). Preserve bits
     * unrelated to bank selection. */
    cr_write(s,0x31,(rg_u8)(l->cr31|1u));
    cr_write(s,0x35,(rg_u8)(l->cr35&0xf0u));
    cr_write(s,0x51,(rg_u8)(l->cr51&0xf3u));
    cr_write(s,0x6a,0);
    if(!(cr_read(s,0x31)&1u) || (cr_read(s,0x35)&15u) ||
       (cr_read(s,0x51)&12u) || (cr_read(s,0x6a)&63u)) return 0;
    s->bank=0; s->bank_valid=1; s->active=1; s->stage=5;
    return 1;
}
static int mode_set(void *ctx,RG_Mode *m)
{
    S3TrioState *s=(S3TrioState *)ctx;
    if(!m || m->width!=640u || m->height!=480u || m->format!=RG_FMT_INDEX8)
        return 0;
    s->stage=2; s->mode_attempted=1;
    if(!s->io.set_mode(s->io.cookie,S3TRIO_BIOS_640X480X8) ||
       !program_layout(s)) return 0;
    m->stride=s->layout.stride;
    /* Initially expose visible bytes only. */
    m->capacity=307200UL;
    return 1;
}
static void shutdown(void *ctx)
{
    S3TrioState *s=(S3TrioState *)ctx;
    unsigned attempted=s->mode_attempted;
    /* A submitted command may have partially executed. Never replay it
     * in software. Reset a faulted engine before the BIOS restores DOS. */
    if(s->engine.fault && s->engine.submitted && s->io.out_word) {
        s->io.out_word(s->io.cookie,0x42e8u,0x8000u);
        s->io.out_word(s->io.cookie,0x42e8u,0x4000u);
    }
    s->engine.enabled=0;
    s->mode_attempted=0; s->bank_valid=0; s->active=0;
    if(attempted) s->io.restore(s->io.cookie);
}
static void select_bank(S3TrioState *s,unsigned bank)
{
    if(!s->bank_valid || s->bank!=bank) {
        if(s->bank_scheme==S3TRIO_BANK_LEGACY) {
            rg_u8 lo=cr_read(s,0x35),hi=cr_read(s,0x51);
            cr_write(s,0x35,(rg_u8)((lo&0xf0u)|(bank&15u)));
            if((hi&12u)!=((bank>>2)&12u))
                cr_write(s,0x51,(rg_u8)((hi&0xf3u)|((bank>>2)&12u)));
        } else cr_write(s,0x6a,(rg_u8)bank);
        s->bank=bank; s->bank_valid=1;
    }
}
int s3trio_resume(S3TrioState *s)
{
    rg_offset bytes;
    if(!s || !s->active || s->bank_scheme!=S3TRIO_BANK_LEGACY ||
       s->engine.enabled || s->engine.fault || !s->io.resume_mode) return 0;
    bytes=s->id.reported_bytes;
    s->active=0; s->bank_valid=0;
    if(!s->io.resume_mode(s->io.cookie,S3TRIO_BIOS_640X480X8) ||
       !program_layout(s) || s->id.reported_bytes!=bytes) {
        s->active=0; s->bank_valid=0;
        return 0;
    }
    /* A VDD mode callback returns a canonical mode, not the suspended
     * CPU aperture. Leave physical bank zero from program_layout: the
     * VDD may use it before foreground drawing resumes. */
    s->bank_valid=0;
    return 1;
}
int s3trio_snapshot_layout(S3TrioState *s,S3TrioLayout *l)
{
    if (!s || !l || !s->active || s->engine.fault) return 0;
    /* Index-only reads, no unlock, memory access or cache updates. */
    read_layout(s,l);
    return 1;
}
int s3trio_bank_smoke(S3TrioState *s)
{
    rg_u8 saved[5];
    unsigned i;
    int ok=1;
    if(!s || !s->active || s->engine.fault || s->engine.enabled) return 0;
    /* Same aperture offset in all five visible 64 KiB banks. Read all
     * originals before writing anything, and check all distinct tags
     * after writing all of them (aliasing cannot pass). */
    s->bank_valid=0;
    for(i=0;i<5u;++i) {
        select_bank(s,i);
        saved[i]=s->io.mem_read(s->io.cookie,16u);
    }
    for(i=0;i<5u;++i) {
        select_bank(s,i);
        s->io.mem_write(s->io.cookie,16u,(rg_u8)(0x51u+i));
    }
    for(i=0;i<5u;++i) {
        select_bank(s,i);
        if(s->io.mem_read(s->io.cookie,16u)!=(rg_u8)(0x51u+i)) ok=0;
    }
    /* Restore even when there was aliasing; the original values of
     * aliased locations were identical before any test write. */
    for(i=0;i<5u;++i) {
        select_bank(s,i);
        s->io.mem_write(s->io.cookie,16u,saved[i]);
    }
    for(i=0;i<5u;++i) {
        select_bank(s,i);
        if(s->io.mem_read(s->io.cookie,16u)!=saved[i]) ok=0;
    }
    select_bank(s,0);
    return ok;
}
static int valid(S3TrioState *s,rg_offset off,unsigned n)
{
    return s->active && !s->engine.fault && off<307200UL && (rg_offset)n<=307200UL-off;
}
static rg_u8 read_byte(void *ctx,rg_offset off)
{
    S3TrioState *s=(S3TrioState *)ctx;
    if(!valid(s,off,1)) return 0;
    select_bank(s,(unsigned)(off>>16));
    return s->io.mem_read(s->io.cookie,(unsigned)(off&65535UL));
}
static void write_byte(void *ctx,rg_offset off,rg_u8 v)
{
    S3TrioState *s=(S3TrioState *)ctx;
    if(!valid(s,off,1)) return;
    select_bank(s,(unsigned)(off>>16));
    s->io.mem_write(s->io.cookie,(unsigned)(off&65535UL),v);
}
/* Shared split calculation for both directions; the S3 aperture has
 * one read/write bank, unlike ET4000's independent bank selectors. */
static unsigned bank_chunk(S3TrioState *s,rg_offset off,unsigned n)
{
    rg_offset room=65536UL-(off&65535UL);
    select_bank(s,(unsigned)(off>>16));
    return room<n?(unsigned)room:n;
}
static void read_block(void *ctx,rg_offset off,rg_u8 *p,unsigned n)
{
    S3TrioState *s=(S3TrioState *)ctx;
    unsigned k;
    if(!valid(s,off,n)) {
        /* Like scalar read_byte, return zero on a faulted active surface
         * without touching an engine-owned aperture. Caller must abort. */
        if(s->active && s->engine.fault && off<307200UL &&
           (rg_offset)n<=307200UL-off) memset(p,0,n);
        return;
    }
    while(n) {
        k=bank_chunk(s,off,n);
        s->io.mem_read_block(s->io.cookie,(unsigned)(off&65535UL),p,k);
        p+=k; off+=k; n-=k;
    }
}
static void write_block(void *ctx,rg_offset off,const rg_u8 *p,unsigned n)
{
    S3TrioState *s=(S3TrioState *)ctx;
    unsigned k;
    if(!valid(s,off,n)) return;
    while(n) {
        k=bank_chunk(s,off,n);
        s->io.mem_write_block(s->io.cookie,(unsigned)(off&65535UL),p,k);
        p+=k; off+=k; n-=k;
    }
}
static void install(void *ctx,RG_Device *d)
{
    S3TrioState *s=(S3TrioState *)ctx;
    if(s->io.mem_read_block) d->read_block=read_block;
    if(s->io.mem_write_block) d->write_block=write_block;
}
static void palette(void *ctx,unsigned i,rg_u8 r,rg_u8 g,rg_u8 b)
{
    S3TrioState *s=(S3TrioState *)ctx;
    if(!s->active || i>=256u) return;
    s->io.out_port(s->io.cookie,0x3c8u,(rg_u8)i);
    s->io.out_port(s->io.cookie,0x3c9u,(rg_u8)(r>>2));
    s->io.out_port(s->io.cookie,0x3c9u,(rg_u8)(g>>2));
    s->io.out_port(s->io.cookie,0x3c9u,(rg_u8)(b>>2));
}
void s3trio_setup(S3TrioState *s,S3TrioPort io)
{
    memset(s,0,sizeof(*s)); s->io=io;
}
void s3trio_make_hardware(S3TrioState *s,RG_Hardware *hw)
{
    hw->context=s; hw->initialize=init; hw->set_mode=mode_set;
    hw->shutdown=shutdown; hw->read_byte=read_byte; hw->write_byte=write_byte;
    hw->set_palette=palette; hw->install_accel=install;
}

/* Engine register gate and bitmap definition. Called only by the
 * explicit engine experiment, after the ordinary DOS mode opens. */
int s3trio_engine_gate(S3TrioState *s)
{
    S3TrioEngine *e=&s->engine;
    e->cr40_before=cr_read(s,0x40);
    e->cr50_before=cr_read(s,0x50);
    cr_write(s,0x40,(rg_u8)(e->cr40_before|1u));
    e->cr40_after=cr_read(s,0x40);
    if(!(e->cr40_after&1u)) return 0;
    return 1;
}
int s3trio_engine_pitch(S3TrioState *s)
{
    S3TrioEngine *e=&s->engine;
    /* CR50 bits 7,6,0 = screen width, bits 5,4 = pixel length.
     * 640, 8bpp (with 4AE8 bit 2); preserve unrelated bits. */
    cr_write(s,0x50,(rg_u8)((e->cr50_before&0x0eu)|0x40u));
    e->cr50_after=cr_read(s,0x50);
    return (e->cr50_after&0xf1u)==0x40u;
}

/* Engine setup is already complete. Capture a verified bank-zero
 * layout, rather than repeating engine programming after rearm.
 * This uses only indexed CRTC access, never enhanced command ports. */
int s3trio_engine_capture_mode(S3TrioState *s)
{
    if (!s || !s->active || !s->engine.prepared || s->engine.fault ||
        s->engine.submitted || !(cr_read(s,0x40)&1u) ||
        (cr_read(s,0x50)&0xf1u)!=0x40u) return 0;
    s->bank_valid=0;
    select_bank(s,0);
    s->bank_valid=0;
    return !(cr_read(s,0x35)&15u) && !(cr_read(s,0x51)&12u);
}
