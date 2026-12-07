#include "pal_s3_session.h"
#include "pal_display_format.h"
#include "pal_boottrace.h"
#include "rg_gdi_blit.h"

int pal_s3_trial_permitted(unsigned long flags,unsigned kib,unsigned key)
{
    return (flags&0x0031UL)==0x0011UL &&
        kib==PAL_S3_TRIAL_KIB && key==PAL_S3_TRIAL_KEY;
}
int pal_s3_candidate(PAL_GDIINFO *info,unsigned long flags,unsigned kib,unsigned key)
{
    return pal_s3_trial_permitted(flags,kib,key) &&
        pal_display_candidate(info,PAL_DISPLAY_INDEX8,640u,480u,sizeof(PAL_PDEVICE));
}
/* Small reversible startup check through the actual GDI dispatch.
 * This strip straddles the 64 KiB aperture boundary (offset 65534).
 * It runs before the cursor or PDEVICE is published; it changes no
 * visible contents on success. The full DOS oracle remains separate. */
#define SMOKE_X 254
#define SMOKE_Y 102
#define SMOKE_W 8
#define SMOKE_H 2
static int smoke_match(RG_Device *d,const rg_u8 *expected)
{
    int x,y;
    rg_pixel actual=0;
    for (y=0;y<SMOKE_H;++y) for (x=0;x<SMOKE_W;++x) {
        if (!rg_get_pixel(d,SMOKE_X+x,SMOKE_Y+y,&actual) ||
            actual!=expected[y*SMOKE_W+x]) {
            pal_boottrace_hex("S3 SMOKE X",x);
            pal_boottrace_hex("S3 SMOKE Y",y);
            pal_boottrace_hex("S3 SMOKE WANT",expected[y*SMOKE_W+x]);
            pal_boottrace_hex("S3 SMOKE GOT",(unsigned)actual);
            return 0;
        }
    }
    return 1;
}
static int engine_smoke(PAL_S3Session *s,PAL_U32 token)
{
    RG_Device oracle,*d=&s->host.device;
    rg_u8 saved[SMOKE_W*SMOKE_H],expected[SMOKE_W*SMOKE_H];
    int x,y,ok=1;
    rg_pixel pixel;
    if (!rg_init(&oracle,expected,SMOKE_W,SMOKE_H,SMOKE_W,
                 sizeof(expected),RG_FMT_INDEX8)) return 0;
    for (y=0;y<SMOKE_H;++y) for (x=0;x<SMOKE_W;++x) {
        if (!rg_get_pixel(d,SMOKE_X+x,SMOKE_Y+y,&pixel)) return 0;
        saved[y*SMOKE_W+x]=(rg_u8)pixel;
        expected[y*SMOKE_W+x]=(rg_u8)(x*31+y*17);
    }
    for (y=0;y<SMOKE_H;++y) for (x=0;x<SMOKE_W;++x)
        if (!rg_put_pixel(d,SMOKE_X+x,SMOKE_Y+y,expected[y*SMOKE_W+x]))
            ok=0;
    if (ok && !s->card.engine.fault) {
        ok=rg_gdi_blit_solid(d,SMOKE_X+1,SMOKE_Y,5,SMOKE_H,0x00f00021UL,0x5a);
        rg_software_fill(&oracle,1,0,5,SMOKE_H,0x5a);
        ok=ok && !s->card.engine.fault && smoke_match(d,expected);
    }
    if (ok) {
        ok=pal_screen_host_bitblt(&s->host,token,SMOKE_X+2,SMOKE_Y,
                         token,SMOKE_X,SMOKE_Y,6,SMOKE_H,0x00cc0020UL);
        rg_software_blit(&oracle,&oracle,2,0,0,0,6,SMOKE_H,RG_ROP_COPY);
        ok=ok && !s->card.engine.fault && smoke_match(d,expected);
    }
    if (ok) {
        ok=pal_screen_host_bitblt(&s->host,token,SMOKE_X,SMOKE_Y,
                         token,SMOKE_X+2,SMOKE_Y,6,SMOKE_H,0x00660046UL);
        rg_software_blit(&oracle,&oracle,0,0,2,0,6,SMOKE_H,RG_ROP_XOR);
        ok=ok && !s->card.engine.fault && smoke_match(d,expected);
    }
    /* A timeout quarantines the aperture. Close/BIOS restore is the
     * only recovery; never write back through a faulted engine. */
    if (s->card.engine.fault) return 0;
    for (y=0;y<SMOKE_H;++y) for (x=0;x<SMOKE_W;++x)
        if (!rg_put_pixel(d,SMOKE_X+x,SMOKE_Y+y,saved[y*SMOKE_W+x])) ok=0;
    if (!smoke_match(d,saved)) ok=0;
    if (!ok || s->card.engine.fills!=1UL || s->card.engine.blits!=2UL ||
        s->card.engine.fallbacks) return 0;
    /* Count actual Windows workload separately from startup commands. */
    s->card.engine.fills=0;
    s->card.engine.blits=0;
    return 1;
}

int pal_s3_session_start(PAL_S3Session *s,S3TrioPort io,unsigned long flags,
                         unsigned kib,unsigned key,unsigned accel,PAL_U32 token)
{
    S3TrioIdentity id;
    if (!s || !token || s->host.running || s->host.binding.active ||
        !pal_s3_trial_permitted(flags,kib,key) || accel>1u ||
        (accel && (!io.in_word || !io.out_word))) return 0;
    if (!s3trio_identify(&io,&id) ||
        id.reported_bytes!=(rg_offset)kib*1024UL) {
        pal_boottrace("S3 ID/CAPACITY FAIL");
        return 0;
    }
    pal_boottrace("S3 ID/CAPACITY OK");
    s3trio_setup(&s->card,io);
    s3trio_make_hardware(&s->card,&s->hardware);
    if (!pal_screen_host_start(&s->host,&s->hardware,640u,480u,token)) {
        pal_boottrace_hex("S3 STARTUP STAGE",s->card.stage);
        return 0;
    }
    if (s->card.id.reported_bytes!=id.reported_bytes) {
        pal_screen_host_stop(&s->host);
        return 0;
    }
    pal_boottrace_hex("S3 STARTUP STAGE",s->card.stage);
    if (accel) {
        pal_boottrace("S3 ENGINE INIT ENTER");
        if (!s3trio_enable_engine(&s->card,&s->host.device)) {
            pal_boottrace("S3 ENGINE INIT FAIL");
            pal_s3_session_report(s);
            pal_screen_host_stop(&s->host);
            return 0;
        }
        pal_boottrace("S3 ENGINE INIT OK");
        if (!engine_smoke(s,token)) {
            pal_boottrace("S3 ENGINE SMOKE FAIL");
            pal_s3_session_report(s);
            pal_screen_host_stop(&s->host);
            return 0;
        }
        pal_boottrace("S3 ENGINE SMOKE OK");
    } else pal_boottrace("S3 SOFTWARE RENDERER");
    return 1;
}


void pal_s3_session_report(const PAL_S3Session *s)
{
    const S3TrioEngine *e;
    if (!s) return;
    e=&s->card.engine;
    (void)e;
    pal_boottrace_hex("S3 ENGINE STAGE",e->stage);
    pal_boottrace_hex("S3 ENGINE FAULT",e->fault);
    pal_boottrace_hex("S3 ENGINE SUBMITTED",e->submitted);
    pal_boottrace_hex("S3 ENGINE STATUS",e->last_status);
    pal_boottrace_hex("S3 ENGINE FILLS HI",(unsigned)(e->fills>>16));
    pal_boottrace_hex("S3 ENGINE FILLS LO",(unsigned)(e->fills&65535UL));
    pal_boottrace_hex("S3 ENGINE BLITS HI",(unsigned)(e->blits>>16));
    pal_boottrace_hex("S3 ENGINE BLITS LO",(unsigned)(e->blits&65535UL));
    pal_boottrace_hex("S3 ENGINE FALLBACKS HI",(unsigned)(e->fallbacks>>16));
    pal_boottrace_hex("S3 ENGINE FALLBACKS LO",(unsigned)(e->fallbacks&65535UL));
}
