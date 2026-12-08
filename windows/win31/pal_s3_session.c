#include "pal_s3_session.h"
#include "pal_display_format.h"
#include "pal_boottrace.h"
#include "pal_trial_gate.h"
#include "rg_gdi_blit.h"

PAL_S3Route pal_s3_profile_route(const PAL_S3Profile *p)
{
    if (!p || p->kib!=PAL_S3_TRIAL_KIB || p->key!=PAL_S3_TRIAL_KEY ||
        p->accel>1u) return PAL_S3_BLOCKED;
    if ((p->flags&0x0031UL)==0x0011UL) return PAL_S3_STANDARD;
    /* These OEM filenames are candidates, NOT validated pairings or
     * loaded-module identity. Require working vendor-installed config,
     * explicit second key and a live VDD API address at activation. */
    if ((p->flags&0x0031UL)==0x0021UL && p->enh_key==PAL_S3_ENH_KEY &&
        pal_win31_same_ascii(p->vdd,"VDDS3764.386") &&
        pal_win31_same_ascii(p->grabber,"S3911GRB.3GR"))
        return PAL_S3_ENH_STARTUP;
    return PAL_S3_BLOCKED;
}
int pal_s3_candidate(PAL_GDIINFO *info,const PAL_S3Profile *p)
{
    return pal_s3_profile_route(p)!=PAL_S3_BLOCKED &&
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
static int smoke_match(PAL_S3Session *s,const rg_u8 *expected)
{
    int x,y;
    RG_Device *d=&s->host.device;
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
        /* With an authoritative shadow, the logical read alone would
         * certify the mirror even if the physical command did nothing. */
        if (s->card.engine.mirror) {
            rg_offset off=(rg_offset)(SMOKE_Y+y)*d->surface.stride+SMOKE_X+x;
            rg_u8 physical=s->hardware.read_byte(s->hardware.context,off);
            if (physical!=expected[y*SMOKE_W+x]) {
                pal_boottrace_hex("S3 SMOKE PHYSICAL X",x);
                pal_boottrace_hex("S3 SMOKE PHYSICAL Y",y);
                pal_boottrace_hex("S3 SMOKE PHYSICAL GOT",physical);
                return 0;
            }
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
        ok=ok && !s->card.engine.fault && smoke_match(s,expected);
    }
    if (ok) {
        ok=pal_screen_host_bitblt(&s->host,token,SMOKE_X+2,SMOKE_Y,
                         token,SMOKE_X,SMOKE_Y,6,SMOKE_H,0x00cc0020UL);
        rg_software_blit(&oracle,&oracle,2,0,0,0,6,SMOKE_H,RG_ROP_COPY);
        ok=ok && !s->card.engine.fault && smoke_match(s,expected);
    }
    if (ok) {
        ok=pal_screen_host_bitblt(&s->host,token,SMOKE_X,SMOKE_Y,
                         token,SMOKE_X+2,SMOKE_Y,6,SMOKE_H,0x00660046UL);
        rg_software_blit(&oracle,&oracle,0,0,2,0,6,SMOKE_H,RG_ROP_XOR);
        ok=ok && !s->card.engine.fault && smoke_match(s,expected);
    }
    /* A timeout quarantines the aperture. Close/BIOS restore is the
     * only recovery; never write back through a faulted engine. */
    if (s->card.engine.fault) return 0;
    for (y=0;y<SMOKE_H;++y) for (x=0;x<SMOKE_W;++x)
        if (!rg_put_pixel(d,SMOKE_X+x,SMOKE_Y+y,saved[y*SMOKE_W+x])) ok=0;
    if (!smoke_match(s,saved)) ok=0;
    if (!ok || s->card.engine.fills!=1UL || s->card.engine.blits!=2UL ||
        s->card.engine.fallbacks) return 0;
    /* Count actual Windows workload separately from startup commands. */
    s->card.engine.fills=0;
    s->card.engine.blits=0;
    return 1;
}

int pal_s3_session_start(PAL_S3Session *s,S3TrioPort io,const PAL_S3Profile *p,
                         const PAL_S3VddOps *vdd,PAL_U32 token)
{
    S3TrioIdentity id;
    PAL_S3Route route=pal_s3_profile_route(p);
    if (!s || !token || s->host.running || s->host.binding.active ||
        route==PAL_S3_BLOCKED || s->vdd ||
        (route==PAL_S3_ENH_STARTUP &&
         (!vdd || !vdd->begin || !vdd->register_screen ||
          !vdd->capture || !vdd->end || !io.resume_mode ||
          (p->accel && !vdd->capture_engine))) ||
        (p->accel && (!io.in_word || !io.out_word))) return 0;
    if (!s3trio_identify(&io,&id) ||
        id.reported_bytes!=(rg_offset)p->kib*1024UL) {
        pal_boottrace("S3 ID/CAPACITY FAIL");
        return 0;
    }
    pal_boottrace("S3 ID/CAPACITY OK");
    s3trio_setup(&s->card,io);
    /* The supplied OEM VDD tracks CR35/CR51, not CR6A.
     * Begin coordination before changing mode; register after validation. */
    if (route==PAL_S3_ENH_STARTUP) {
        s->card.bank_scheme=S3TRIO_BANK_LEGACY;
        if (!vdd->begin(s)) return 0;
        s->vdd=vdd;
    }
    s3trio_make_hardware(&s->card,&s->hardware);
    if (!pal_screen_host_start(&s->host,&s->hardware,640u,480u,token)) {
        pal_boottrace_hex("S3 STARTUP STAGE",s->card.stage);
        pal_s3_session_stop(s);
        return 0;
    }
    if (s->card.id.reported_bytes!=id.reported_bytes) {
        pal_s3_session_stop(s);
        return 0;
    }
    pal_boottrace_hex("S3 STARTUP STAGE",s->card.stage);
    if (route==PAL_S3_ENH_STARTUP) {
        if (!vdd->register_screen(s)) {
            pal_s3_session_stop(s);
            return 0;
        }
        pal_boottrace("S3 LEGACY BANK SMOKE ENTER");
        if (!s3trio_bank_smoke(&s->card)) {
            pal_boottrace("S3 LEGACY BANK SMOKE FAIL");
            pal_s3_session_stop(s);
            return 0;
        }
        pal_boottrace("S3 LEGACY BANK SMOKE OK");
        if (!vdd->capture()) {
            pal_s3_session_stop(s);
            return 0;
        }
        pal_boottrace("S3 INITIAL LAYOUT");
        pal_s3_session_report_layout(s);
    }
    if (p->accel) {
        if (s->vdd && !s->card.engine.mirror) {
            pal_boottrace("S3 ENGINE MIRROR REQUIRED");
            pal_s3_session_stop(s);
            return 0;
        }
        pal_boottrace("S3 ENGINE INIT ENTER");
        if (!s3trio_enable_engine(&s->card,&s->host.device)) {
            pal_boottrace("S3 ENGINE INIT FAIL");
            pal_s3_session_report(s);
            pal_s3_session_stop(s);
            return 0;
        }
        pal_boottrace("S3 ENGINE INIT OK");
        if (!engine_smoke(s,token)) {
            pal_boottrace("S3 ENGINE SMOKE FAIL");
            pal_s3_session_report(s);
            pal_s3_session_stop(s);
            return 0;
        }
        pal_boottrace("S3 ENGINE SMOKE OK");
        if (s->vdd && !s->vdd->capture_engine()) {
            pal_boottrace("S3 ENGINE CAPTURE FAIL");
            pal_s3_session_stop(s);
            return 0;
        }
    } else pal_boottrace("S3 SOFTWARE RENDERER");
    return 1;
}


void pal_s3_session_stop(PAL_S3Session *s)
{
    if (!s) return;
    /* Quiesce VDD callbacks before releasing the hardware session. */
    if (s->vdd) {
        s->vdd->end();
        s->vdd=0;
    }
    pal_screen_host_stop(&s->host);
}

int pal_s3_session_resume(PAL_S3Session *s)
{
    return s && s->vdd && s->host.running && s3trio_resume(&s->card) &&
           pal_s3_session_replay_palette(s);
}

int pal_s3_session_replay_palette(PAL_S3Session *s)
{
    unsigned i;
    RG_Color c;
    if (!s || !s->host.running || !s->card.active) return 0;
    /* The actual GDI palette, not a second hard-coded palette. No GDI,
     * USER, DOS or trace calls from the resident callback. */
    for (i=0;i<256u;++i) {
        if (!rg_palette_get_entry(&s->host.palette,i,&c)) return 0;
        if (!rg_hw_palette(&s->host.binding,i,c.red,c.green,c.blue)) return 0;
    }
    return 1;
}

void pal_s3_session_report(const PAL_S3Session *s)
{
    const S3TrioEngine *e;
    if (!s) return;
    e=&s->card.engine;
    (void)e;
    pal_boottrace_hex("S3 ENGINE STAGE",e->stage);
    pal_boottrace_hex("S3 ENGINE ENABLED",e->enabled);
    pal_boottrace_hex("S3 ENGINE REARMS",e->rearms);
    pal_boottrace_hex("S3 ENGINE INTERRUPTED",e->interrupted);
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

/* Only task context, cursor excluded; report live values rather than
 * cached post-BIOS geometry. The callback never performs file I/O. */
void pal_s3_session_report_layout(PAL_S3Session *s)
{
#ifdef PAL_WIN31_BOOTTRACE
    S3TrioLayout l;
    if (!s || !s3trio_snapshot_layout(&s->card,&l)) return;
    pal_boottrace_hex("S3 LIVE MISC",l.misc);
    pal_boottrace_hex("S3 LIVE CRTC PORT",s->card.id.crtc);
    pal_boottrace_hex("S3 LIVE CR40",l.cr40);
    pal_boottrace_hex("S3 LIVE CR50",l.cr50);
    pal_boottrace_hex("S3 LIVE CR0C",l.cr0c);
    pal_boottrace_hex("S3 LIVE CR0D",l.cr0d);
    pal_boottrace_hex("S3 LIVE CR13",l.cr13);
    pal_boottrace_hex("S3 LIVE CR31",l.cr31);
    pal_boottrace_hex("S3 LIVE CR35",l.cr35);
    pal_boottrace_hex("S3 LIVE CR3A",l.cr3a);
    pal_boottrace_hex("S3 LIVE CR43",l.cr43);
    pal_boottrace_hex("S3 LIVE CR51",l.cr51);
    pal_boottrace_hex("S3 LIVE CR53",l.cr53);
    pal_boottrace_hex("S3 LIVE CR58",l.cr58);
    pal_boottrace_hex("S3 LIVE CR67",l.cr67);
    pal_boottrace_hex("S3 LIVE CR69",l.cr69);
    pal_boottrace_hex("S3 LIVE CR6A",l.cr6a);
    pal_boottrace_hex("S3 LIVE SR2",l.seq2);
    pal_boottrace_hex("S3 LIVE SR4",l.seq4);
    pal_boottrace_hex("S3 LIVE GR0",l.gc0);
    pal_boottrace_hex("S3 LIVE GR1",l.gc1);
    pal_boottrace_hex("S3 LIVE GR3",l.gc3);
    pal_boottrace_hex("S3 LIVE GR4",l.gc4);
    pal_boottrace_hex("S3 LIVE GR5",l.gc5);
    pal_boottrace_hex("S3 LIVE GR6",l.gc6);
    pal_boottrace_hex("S3 LIVE GR8",l.gc8);
#else
    (void)s;
#endif
}
