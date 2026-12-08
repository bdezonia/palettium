/* Native C bridge with stand-in resident ABI and hook. Run each scenario
 * in a fresh process to model the one-registration-per-Windows-boot rule.
 * These are not emulated VMM calls or an assembly execution test. */
#include <stdio.h>
#include <stdlib.h>
#include "pal_s3_vdd.h"
#include "pal_hook.h"
#include "pal_screen_backing.h"
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL VDD line %d: %s\n",__LINE__,#x); return 1; } } while (0)
static unsigned scenario,lookup,install,assist_on,assist_off,reg,capt,remove_count,resumes;
static unsigned errors,layouts,trace_snapshots,trace_captures,engine_captures;
static unsigned in_restore,mode_flags=1,engine_abandoned;
static PAL_S3Session session;
static PAL_Cursor16 cursor;
static rg_u8 vram[307200],original[307200],transfer[64];
static unsigned allocs,frees,reads,writes,palettes,invalid_layout,interrupt_replay;
static unsigned layout_reads,cursor_claims,registration_done,capture_done;
static rg_offset last_read_off;
static rg_u8 read_byte(void *ctx,rg_offset off)
{ (void)ctx; if (!registration_done || !capture_done) ++errors; ++reads; return vram[off]; }
static void write_byte(void *ctx,rg_offset off,rg_u8 value)
{ (void)ctx; ++writes; vram[off]=value; }
static void read_block(void *ctx,rg_offset off,rg_u8 *p,unsigned n)
{
    (void)ctx;
    if (!registration_done || !capture_done) ++errors;
    ++reads; last_read_off=off; memcpy(p,vram+off,n);
    if (scenario==11u && reads==1u) pal_s3_vdd_notify(0x4001u);
}
static void write_block(void *ctx,rg_offset off,const rg_u8 *p,unsigned n)
{
    (void)ctx; ++writes; memcpy(vram+off,p,n);
    if (scenario==14u && off+n==sizeof(vram) && session.card.engine.prepared) invalid_layout=1;
    if (interrupt_replay) {
        interrupt_replay=0;
        pal_s3_vdd_notify(0x4001u);
    }
}
int pal_s3_backing_alloc(PAL_BackingBlock *b,unsigned n)
{
    if (scenario==8u && allocs==3u) return 0;
    b->bytes=malloc(n);
    if (!b->bytes) return 0;
    ++allocs;
    return 1;
}
void pal_s3_backing_free(PAL_BackingBlock *b)
{ ++frees; free(b->bytes); }
int pal_cursor16_try_hold_idle(PAL_Cursor16 *c)
{
    ++cursor_claims;
    if (c->draw_depth || c->composing) return 0;
    c->draw_depth=1;
    return 1;
}
int s3trio_snapshot_layout(S3TrioState *s,S3TrioLayout *l)
{
    ++layout_reads;
    if (!s->active) return 0;
    memset(l,0,sizeof(*l));
    l->height=480; l->stride=640; l->cr13=80;
    l->gc5=invalid_layout?0:0x40;
    l->cr40=1; l->cr50=0x40;
    return 1;
}
void s3trio_pause_engine(S3TrioState *s)
{
    if (s->engine.stage) { s->engine.enabled=0; s->engine.prepared=0; s->engine.submitted=0; ++s->engine.epoch; }
}
int s3trio_engine_capture_mode(S3TrioState *s)
{
    if (s!=&session.card || !s->engine.stage) return 0;
    ++engine_captures;
    return 1;
}
int s3trio_rearm_engine(S3TrioState *s,RG_Device *d)
{
    if (s->engine.enabled || !s->engine.mirror || d!=&session.host.device ||
        !session.host.defer_palette) return 0;
    if (!in_restore) ++errors;
    s->engine.prepared=1; ++s->engine.rearms;
    if (scenario==13u) invalid_layout=1;
    if (scenario==15u) { s->engine.fault=1; s->engine.prepared=0; return 0; }
    return 1;
}
void s3trio_publish_engine(S3TrioState *s)
{
    if (in_restore) ++errors;
    s->engine.enabled=s->engine.prepared;
}
int pal_s3_session_replay_palette(PAL_S3Session *s)
{ ++palettes; return s==&session && s->host.defer_palette; }
unsigned pal_s3_vdd_lookup(void) { ++lookup; return scenario!=1u; }
unsigned pal_hook_install(void) { ++install; return scenario==2u?0u:scenario==3u?2u:1u; }
unsigned pal_hook_remove(void) { ++remove_count; return 1; }
unsigned pal_hook_read(unsigned idx) { if (idx>PAL_HOOK_QUERY) ++errors; return 0; }
void pal_boottrace(const char *event)
{
    if (!strcmp(event,"S3 VDD SWITCH SNAPSHOT")) ++trace_snapshots;
}
void pal_boottrace_hex(const char *event,unsigned value)
{
    if (!strcmp(event,"S3 VDD RESTORE CAPTURES")) trace_captures=value;
    if (!strcmp(event,"S3 VDD ENGINE ABANDONED")) engine_abandoned=value;
}
unsigned pal_s3_vdd_assist(unsigned enable)
{
    if (enable) { ++assist_on; if (!lookup || !install || reg) ++errors; }
    else { ++assist_off; if (!assist_on || remove_count) ++errors; }
    return 0; /* donor ignores returned AL */
}
unsigned pal_s3_vdd_register(void)
{
    ++reg;
    if (!assist_on || assist_off || !session.host.running || reads || writes) ++errors;
    if (scenario==5u) pal_s3_vdd_restore_event();
    registration_done=scenario!=4u && scenario!=5u;
    return scenario!=4u;
}
void pal_s3_vdd_capture(unsigned prepared)
{
    mode_flags=prepared?3u:1u;
    if (prepared!=session.card.engine.prepared) ++errors;
    ++capt;
    if (!registration_done || assist_off) ++errors;
    if (capt==1u && (reads || writes)) ++errors;
    if (scenario==6u || (capt>1u && in_restore)) pal_s3_vdd_restore_event();
    if (scenario!=6u) capture_done=1;
}
int pal_s3_session_resume(PAL_S3Session *s)
{
    ++resumes;
    if (s!=&session || pal_s3_vdd_cursor_ready()) ++errors;
    /* An accidental nested invocation must not enter the hardware again. */
    pal_s3_vdd_restore_event();
    if (scenario==5u || scenario==6u || scenario==7u) return 0;
    invalid_layout=0;
    return 1;
}
void pal_s3_session_report_layout(PAL_S3Session *s)
{
    ++layouts;
    if (s!=&session) ++errors;
}
static void restore_event(void)
{
    in_restore=1;
    pal_s3_vdd_restore_event();
    in_restore=0;
}
int main(int argc,char **argv)
{
    const PAL_S3VddOps *ops=pal_s3_vdd_native_ops();
    CHECK(argc==2 && ops!=0);
    scenario=(unsigned)atoi(argv[1]);
    CHECK(pal_s3_vdd_cursor_ready());
    pal_s3_vdd_notify(0x4001u);
    restore_event();
    CHECK(!resumes && pal_s3_vdd_cursor_ready());
    if (scenario>=1u && scenario<=3u) {
        CHECK(!ops->begin(&session));
        CHECK(lookup==1 && install==(scenario!=1u) && !assist_on && !reg);
        if (scenario==3u) CHECK(!ops->begin(&session) && lookup==1);
        CHECK(!errors);
        return 0;
    }
    CHECK(ops->begin(&session) && assist_on==1u);
    CHECK(!ops->begin(&session));
    CHECK(!ops->register_screen(&session)); /* not active yet */
    session.vdd=ops;
    session.host.running=1; session.card.active=1; session.card.bank_valid=1;
    {
        RG_VramOps bytes;
        rg_offset i;
        bytes.read_byte=read_byte; bytes.write_byte=write_byte;
        CHECK(rg_init_vram(&session.host.device,640,480,640,307200,
                           RG_FMT_INDEX8,bytes,0));
        session.host.device.read_block=read_block;
        session.host.device.write_block=write_block;
        for (i=0;i<sizeof(vram);++i) vram[i]=(rg_u8)(i^(i>>8)^(i>>16));
        memcpy(original,vram,sizeof(vram));
    }
    pal_s3_vdd_bind_cursor(&cursor);
    if (scenario==8u) {
        CHECK(!ops->register_screen(&session) && !reg && allocs==3 && frees==3);
        ops->end();
        CHECK(frees==allocs && !errors);
        return 0;
    }
    if (scenario==4u || scenario==5u) {
        CHECK(!ops->register_screen(&session));
        CHECK(reg==1u && resumes==(scenario==5u));
    } else {
        CHECK(ops->register_screen(&session) && reg==1u);
        CHECK(!ops->register_screen(&session) && reg==1u);
        CHECK(!reads && !writes && session.host.device.read_block==read_block);
        if (scenario==11u) {
            CHECK(!ops->capture() && reads==1 && !writes);
            CHECK(session.host.device.read_block==read_block && session.card.active);
            ops->end();
            CHECK(frees==allocs && !errors);
            return 0;
        }
        CHECK(ops->capture()==(scenario!=6u));
        CHECK(capt==1u);
        if (scenario!=6u) {
            unsigned start_reads=reads,start_writes=writes;
            unsigned start_layout=layout_reads,start_claims=cursor_claims;
            CHECK(start_reads==10 && !writes && last_read_off==0);
            CHECK(session.card.engine.mirror!=0);
            if (scenario>=12u) {
                session.card.engine.stage=4; session.card.engine.enabled=1; session.card.engine.prepared=1;
                CHECK(ops->capture_engine() && engine_captures==1 && capt==2 && mode_flags==3);
                start_layout=layout_reads;
            }
            /* Shadow reads work from startup; both scalar and cross-chunk
             * foreground writes still update the physical screen. */
            CHECK(rg_read_byte(&session.host.device,65535)==original[65535]);
            CHECK(rg_put_pixel(&session.host.device,639,479,0x33));
            original[307199]=0x33;
            memset(transfer,0x5a,sizeof(transfer));
            session.host.device.write_block(session.host.device.vram_context,32740,transfer,sizeof(transfer));
            memcpy(original+32740,transfer,sizeof(transfer));
            CHECK(!memcmp(vram,original,sizeof(vram)) && reads==start_reads);
            start_writes=writes;

            /* Reproduce the v0193 fatal case: at 4001 the cursor is busy
             * and hardware is already in a non-Windows layout. No read,
             * cursor claim, or fault must occur in this notification. */
            cursor.draw_depth=1; invalid_layout=1;
            pal_s3_vdd_notify(0x4001u);
            if (scenario==12u) CHECK(!session.card.engine.enabled && !session.card.engine.rearms);
            CHECK(!pal_s3_vdd_cursor_ready() && !pal_s3_vdd_trace_pending());
            CHECK(reads==start_reads && writes==start_writes &&
                  layout_reads==start_layout && cursor_claims==start_claims &&
                  session.host.defer_palette && session.card.active);
            pal_s3_vdd_notify(0x4001u);
            memset(vram,0x77,131072);
            CHECK(rg_read_byte(&session.host.device,65535)==original[65535]);
            memset(transfer,0xa5,sizeof(transfer));
            session.host.device.write_block(session.host.device.vram_context,65510,transfer,sizeof(transfer));
            memcpy(original+65510,transfer,sizeof(transfer));
            memset(transfer,0,sizeof(transfer));
            session.host.device.read_block(session.host.device.vram_context,65510,transfer,sizeof(transfer));
            CHECK(!memcmp(transfer,original+65510,sizeof(transfer)));
            CHECK(rg_put_pixel(&session.host.device,639,479,0x51));
            original[307199]=0x51;
            CHECK(reads==start_reads && writes==start_writes);
            pal_s3_vdd_sync(); /* cannot replay while background */
            CHECK(writes==start_writes && !palettes);
            restore_event(); /* independent of cursor/layout gate */
            CHECK(resumes==(scenario==13u?2u:1u));
            if (scenario==15u) {
                CHECK(!session.card.active && session.card.engine.fault && capt==2u);
                pal_s3_vdd_notify(0x4002u);
                cursor.draw_depth=0;
                pal_s3_vdd_sync();
                CHECK(writes==start_writes && !palettes && !pal_s3_vdd_cursor_ready());
                ops->end();
                CHECK(frees==allocs && !errors);
                return 0;
            }
            CHECK(capt==(scenario==7u?1u:scenario>=12u?3u:2u));
            if (scenario>=12u) {
                CHECK(engine_captures==2u && !session.card.engine.enabled);
                CHECK(session.card.engine.prepared==(scenario!=13u));
                CHECK(mode_flags==(scenario==13u?1u:3u));
            }
            if (scenario==9u) invalid_layout=1;
            pal_s3_vdd_notify(0x4002u);
            CHECK(!pal_s3_vdd_cursor_ready() && writes==start_writes);
            pal_s3_vdd_sync(); /* busy task must defer, not poison mode */
            CHECK(!pal_s3_vdd_cursor_ready() && writes==start_writes);
            cursor.draw_depth=0;
            if (scenario==7u) {
                pal_s3_vdd_sync();
                CHECK(!session.card.active && writes==start_writes && !palettes);
                CHECK(pal_s3_vdd_trace_pending());
                pal_s3_vdd_trace_live();
                CHECK(!layouts && trace_snapshots==1 && !trace_captures);
            } else {
                if (scenario==9u) {
                    pal_s3_vdd_sync();
                    CHECK(!pal_s3_vdd_cursor_ready() && writes==start_writes &&
                          !palettes && session.card.active);
                    invalid_layout=0;
                }
                if (scenario==10u) {
                    interrupt_replay=1;
                    pal_s3_vdd_sync();
                    CHECK(writes==start_writes+1 && !pal_s3_vdd_cursor_ready() &&
                          session.host.defer_palette);
                    start_writes=writes;
                    memset(vram,0x77,sizeof(vram));
                    pal_s3_vdd_notify(0x4002u);
                }
                pal_s3_vdd_sync();
                if (scenario==14u) {
                    CHECK(writes==start_writes+(scenario==14u?10u:0u) &&
                          palettes==(scenario==14u?1u:0u) &&
                          !pal_s3_vdd_cursor_ready() && !session.card.engine.enabled);
                    pal_s3_vdd_sync();
                    CHECK(writes==start_writes+(scenario==14u?10u:0u) &&
                          palettes==(scenario==14u?1u:0u));
                    ops->end();
                    CHECK(frees==allocs && !errors);
                    return 0;
                }
                CHECK(!memcmp(vram,original,sizeof(vram)) && writes==start_writes+10);
                CHECK(!session.host.defer_palette && !cursor.draw_depth &&
                      pal_s3_vdd_cursor_ready());
                if (scenario==12u) CHECK(session.card.engine.enabled && session.card.engine.rearms==1);
                if (scenario==13u) {
                    CHECK(!session.card.engine.enabled && session.card.engine.rearms==1);
                    pal_s3_vdd_trace_live();
                    CHECK(engine_abandoned==1u);
                    ops->end();
                    CHECK(frees==allocs && !errors);
                    return 0;
                }
                CHECK(session.host.device.read_block!=read_block &&
                      session.host.device.write_block!=write_block);
                pal_s3_vdd_notify(0x4002u);
                pal_s3_vdd_sync();
                CHECK(writes==start_writes+10 && reads==start_reads);
                /* New foreground changes then another complete switch. */
                rg_write_byte(&session.host.device,0,0x42);
                original[0]=0x42;
                start_writes=writes;
                pal_s3_vdd_notify(0x4001u);
                pal_s3_vdd_sync();
                CHECK(reads==start_reads && session.host.defer_palette);
                memset(vram,0,sizeof(vram));
                restore_event();
                CHECK(resumes==2);
                pal_s3_vdd_notify(0x4002u);
                pal_s3_vdd_sync();
                CHECK(!memcmp(vram,original,sizeof(vram)) && writes==start_writes+10);
                CHECK(pal_s3_vdd_cursor_ready() && !session.card.bank_valid);
                /* Temporary loan also pauses physical access and recovers. */
                session.card.bank_valid=1;
                if (scenario==16u) session.card.engine.submitted=1;
                pal_s3_vdd_notify(0x4005u);
                CHECK(!session.card.bank_valid && !pal_s3_vdd_cursor_ready() &&
                      !pal_s3_vdd_trace_pending());
                start_writes=writes;
                rg_write_byte(&session.host.device,1,0x43);
                original[1]=0x43;
                CHECK(writes==start_writes);
                pal_s3_vdd_notify(0x4006u);
                pal_s3_vdd_sync();
                if (scenario==16u) {
                    CHECK(writes==start_writes && !pal_s3_vdd_cursor_ready());
                    restore_event();
                    CHECK(!session.card.engine.enabled && session.card.engine.prepared);
                    pal_s3_vdd_sync();
                    CHECK(pal_s3_vdd_cursor_ready() && session.card.engine.enabled &&
                          session.card.engine.rearms==3 && !memcmp(vram,original,sizeof(vram)));
                    ops->end();
                    CHECK(frees==allocs && !errors);
                    return 0;
                }
                CHECK(!session.card.bank_valid && pal_s3_vdd_cursor_ready() &&
                      !memcmp(vram,original,sizeof(vram)));
                CHECK(pal_s3_vdd_trace_pending());
                pal_s3_vdd_trace_live();
                CHECK(!pal_s3_vdd_trace_pending());
                CHECK(layouts==1 && trace_snapshots==1 && trace_captures==2);
                if (scenario==12u) CHECK(!session.card.engine.enabled && session.card.engine.rearms==2);
                pal_s3_vdd_trace_live();
                CHECK(layouts==1 && trace_snapshots==1);
            }
        }
        if (scenario==6u || scenario==7u) {
            if (scenario==6u) CHECK(!reads && !writes && session.host.device.read_block==read_block);
            CHECK(!session.card.active);
            restore_event();
            CHECK(resumes==1u);
        }
    }
    ops->end();
    CHECK(assist_off==1u && remove_count==1u && pal_s3_vdd_cursor_ready());
    CHECK(frees==allocs);
    {
        unsigned old=resumes;
        pal_s3_vdd_notify(0x4001u);
        restore_event();
        CHECK(resumes==old && pal_s3_vdd_cursor_ready());
    }
    CHECK(!ops->begin(&session) && lookup==1u && reg==1u);
    CHECK(!errors);
    return 0;
}
