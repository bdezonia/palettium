/* Initial synchronous Trio64 8514-style 2D engine.
 * S3 DB014-B ch. 11 and 13; no MMIO or undocumented register writes.
 * Only full, visible, same-screen INDEX8 operations are accelerated.
 * Clipped/cross-surface cases use the existing software renderer. */
#include "s3trio.h"

/* Internal CRTC ownership belongs to the mode/banking backend. */
int s3trio_engine_gate(S3TrioState *);
int s3trio_engine_pitch(S3TrioState *);

#define GP_STAT 0x9ae8u
#define CMD 0x9ae8u
#define MULT 0xbee8u
#define FRGD_MIX 0xbae8u
#define FRGD_COLOR 0xa6e8u
#define CUR_X 0x86e8u
#define CUR_Y 0x82e8u
#define DEST_X 0x8ee8u
#define DEST_Y 0x8ae8u
#define MAJ 0x96e8u
#define ADVFUNC 0x4ae8u

static void wr(S3TrioState *s,unsigned epoch,unsigned p,unsigned value)
{
    if (s->engine.epoch==epoch) s->io.out_word(s->io.cookie,p,value);
}
/* Busy plus eight low FIFO flags. We require an empty command queue
 * before each setup/command and after every draw; no asynchronous
 * aperture races with cursor, text, or software ROPs. */
static int idle(S3TrioState *s,unsigned epoch,int notify)
{
    unsigned i,v;
    for(i=0;i<60000u;++i) {
        if (s->engine.epoch!=epoch) return 0;
        v=s->io.in_word(s->io.cookie,GP_STAT);
        if (s->engine.epoch!=epoch) return 0;
        s->engine.last_status=v;
        if(v!=0xffffu && !(v&0x02ffu)) return 1;
    }
    if(s->engine.epoch==epoch && !s->engine.fault) {
        s->engine.fault=1;
        if(notify && s->io.engine_fault)
            s->io.engine_fault(s->io.cookie,s->engine.stage,
                               s->engine.last_status,s->engine.submitted);
    }
    return 0;
}
/* An empty FIFO guarantees at least eight slots, enough for the
 * largest group below. All operations are completed synchronously. */
static int before(S3TrioState *s,unsigned epoch)
{
    return !s->engine.fault && s->engine.enabled && idle(s,epoch,1);
}
static int command(S3TrioState *s,unsigned epoch,unsigned cmd)
{
    if (s->engine.epoch!=epoch) return 0;
    s->engine.submitted=1;
    wr(s,epoch,CMD,cmd);
    if(!idle(s,epoch,1)) {
        if (s->engine.epoch!=epoch) s->engine.submitted=0;
        return 0;
    }
    s->engine.submitted=0;
    return 1;
}
static int visible(const RG_Device *d,int x,int y,int w,int h)
{
    return x>=0 && y>=0 && w>0 && h>0 &&
        (long)x+w<=(long)d->surface.width &&
        (long)y+h<=(long)d->surface.height;
}
static void size(S3TrioState *s,unsigned epoch,int w,int h)
{
    wr(s,epoch,MAJ,(unsigned)(w-1));
    wr(s,epoch,MULT,(unsigned)(h-1)); /* minor pixel count index 0 */
}
static void fill(RG_Device *d,int x,int y,int w,int h,rg_pixel color)
{
    S3TrioState *s=(S3TrioState *)d->card_data;
    unsigned epoch;
    if(!s || s->engine.fault) return;
    if(!s->engine.enabled || !visible(d,x,y,w,h)) {
        ++s->engine.fallbacks;
        rg_software_fill(d,x,y,w,h,color);
        return;
    }
    epoch=s->engine.epoch;
    if(s->engine.mirror) rg_software_fill(s->engine.mirror,x,y,w,h,color);
    if(!before(s,epoch)) goto done;
    wr(s,epoch,FRGD_MIX,0x27u); wr(s,epoch,FRGD_COLOR,(unsigned)(color&255u));
    wr(s,epoch,CUR_X,(unsigned)x); wr(s,epoch,CUR_Y,(unsigned)y);
    size(s,epoch,w,h);
    if(command(s,epoch,0x40b1u)) ++s->engine.fills;
done:
    if(s->engine.epoch!=epoch) ++s->engine.interrupted;
}
/* Truth-table nibble to S3 mix. Index (src<<1)|dst is shared RG ROP.
 * Every bitwise result is independently tested against CPU truth. */
static const unsigned mix[16]={
    1,15,14,4,13,0,5,8,12,6,3,9,7,10,11,2
};
static void blit(RG_Device *d,RG_Device *src,int dx,int dy,int sx,int sy,
                 int w,int h,unsigned rop)
{
    S3TrioState *s=(S3TrioState *)d->card_data;
    unsigned cmd=0xc011u,epoch;
    if(!s || s->engine.fault) return;
    if(!s->engine.enabled || src!=d || rop>15u ||
       !visible(d,dx,dy,w,h) || !visible(src,sx,sy,w,h)) {
        ++s->engine.fallbacks;
        rg_software_blit(d,src,dx,dy,sx,sy,w,h,rop);
        return;
    }
    if(rop==10u) return; /* destination unchanged */
    epoch=s->engine.epoch;
    if(s->engine.mirror)
        rg_software_blit(s->engine.mirror,s->engine.mirror,dx,dy,sx,sy,w,h,rop);
    if(!before(s,epoch)) goto done;
    /* Traverse away from overlap in each axis. With vertically
     * displaced rows either horizontal direction is correct. */
    if(dx>sx) {sx+=w-1;dx+=w-1;} else cmd|=0x20u;
    if(dy>sy) {sy+=h-1;dy+=h-1;} else cmd|=0x80u;
    wr(s,epoch,FRGD_MIX,0x60u|mix[rop]);
    wr(s,epoch,CUR_X,(unsigned)sx); wr(s,epoch,CUR_Y,(unsigned)sy);
    wr(s,epoch,DEST_X,(unsigned)dx); wr(s,epoch,DEST_Y,(unsigned)dy);
    size(s,epoch,w,h);
    if(command(s,epoch,cmd)) ++s->engine.blits;
done:
    if(s->engine.epoch!=epoch) ++s->engine.interrupted;
}
static int configure(S3TrioState *s,RG_Device *d,int publish)
{
    S3TrioEngine *e;
    unsigned epoch;
    if(!s || !d || !s->active || d->card_data!=s ||
       d->surface.width!=640u || d->surface.height!=480u ||
       d->surface.format!=RG_FMT_INDEX8 || d->surface.stride!=640UL ||
       !s->io.in_word || !s->io.out_word || s->engine.fault ||
       s->engine.enabled || s->engine.submitted) return 0;
    e=&s->engine; epoch=e->epoch; e->stage=1;
    if(!s3trio_engine_gate(s) || e->epoch!=epoch) return 0;
    e->adv_before=s->io.in_word(s->io.cookie,ADVFUNC);
    if(!idle(s,epoch,publish)) return 0;
    e->stage=2;
    /* Explicitly select the validated packed 8bpp mode, not linear
     * addressing. Retain the BIOS timing and memory organization. */
    if(!s3trio_engine_pitch(s) || e->epoch!=epoch) return 0;
    wr(s,epoch,ADVFUNC,5u);
    if(e->epoch!=epoch) return 0;
    e->adv_after=s->io.in_word(s->io.cookie,ADVFUNC);
    if(!idle(s,epoch,publish)) return 0;
    e->stage=3;
    /* Full visible scissor, through-plane foreground mix, all eight
     * bits readable/writeable. Disable color compare/external clip,
     * use 16-bit register access. Eight writes, after an empty FIFO. */
    wr(s,epoch,MULT,0xe000u);
    wr(s,epoch,MULT,0x1000u); wr(s,epoch,MULT,0x2000u);
    wr(s,epoch,MULT,0x3000u|479u); wr(s,epoch,MULT,0x4000u|639u);
    wr(s,epoch,MULT,0xa000u);
    wr(s,epoch,0xaae8u,0x00ffu); wr(s,epoch,0xaee8u,0x00ffu);
    if(!idle(s,epoch,publish)) return 0;
    e->stage=4; e->prepared=1; e->enabled=(unsigned)publish;
    if(e->epoch!=epoch) { e->enabled=0; e->prepared=0; return 0; }
    d->ops.fill=fill; d->ops.blit=blit;
    return 1;
}
int s3trio_enable_engine(S3TrioState *s,RG_Device *d)
{
    return s && !s->engine.stage && configure(s,d,1);
}
void s3trio_pause_engine(S3TrioState *s)
{
    if (!s || !s->engine.stage) return;
    s->engine.enabled=0; s->engine.prepared=0;
    ++s->engine.epoch;
    if (!s->engine.fault) s->engine.submitted=0;
}
int s3trio_rearm_engine(S3TrioState *s,RG_Device *d)
{
    if (!s || !s->engine.stage || !s->engine.mirror || !configure(s,d,0)) return 0;
    ++s->engine.rearms;
    return 1;
}

void s3trio_publish_engine(S3TrioState *s)
{
    unsigned epoch;
    if (!s || !s->engine.prepared || s->engine.fault) return;
    epoch=s->engine.epoch;
    s->engine.enabled=1;
    if (s->engine.epoch!=epoch || !s->engine.prepared) s->engine.enabled=0;
}
