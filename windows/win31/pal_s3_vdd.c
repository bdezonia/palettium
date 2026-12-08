#include "pal_s3_vdd.h"
#include "pal_boottrace.h"
#if (defined(__WATCOMC__) && !defined(__386__)) || defined(PAL_S3_VDD_HOST_TEST)
#include "pal_hook.h"
#include "pal_screen_backing.h"
#ifdef PAL_S3_VDD_HOST_TEST
extern int pal_s3_backing_alloc(PAL_BackingBlock *,unsigned);
extern void pal_s3_backing_free(PAL_BackingBlock *);
#else
#include <windows.h>
static int pal_s3_backing_alloc(PAL_BackingBlock *b,unsigned n)
{
    HGLOBAL h=GlobalAlloc(GMEM_MOVEABLE|GMEM_NODISCARD,(DWORD)n);
    if (!h) return 0;
    b->bytes=(rg_u8 *)GlobalLock(h);
    if (!b->bytes || !GlobalPageLock(h)) {
        if (b->bytes) GlobalUnlock(h);
        GlobalFree(h);
        b->bytes=0;
        return 0;
    }
    b->handle=(unsigned)h;
    return 1;
}
static void pal_s3_backing_free(PAL_BackingBlock *b)
{
    HGLOBAL h=(HGLOBAL)b->handle;
    GlobalPageUnlock(h);
    GlobalUnlock(h);
    GlobalFree(h);
}
#endif

unsigned PAL_S3_VDD_CALL pal_s3_vdd_lookup(void);
unsigned PAL_S3_VDD_CALL pal_s3_vdd_assist(unsigned enable);
unsigned PAL_S3_VDD_CALL pal_s3_vdd_register(void);
void PAL_S3_VDD_CALL pal_s3_vdd_capture(unsigned engine_ready);

/* Callback data lives in the fixed/preloaded DISPLAY module, never in
 * an Enable stack frame. The VDD has no demonstrated unregister service:
 * prohibit another registration in this Windows boot even after failure. */
static PAL_S3Session * volatile owner;
static volatile unsigned armed,foreground=1u,borrowed,restoring,restore_failed;
static volatile unsigned restore_calls,restore_errors,restore_captures;
static volatile unsigned event_epoch;
static unsigned traced_epoch,traced_replays;
static volatile unsigned registered,capturing;
static unsigned attempted,hook,assisted;
static PAL_ScreenBacking backing;
static PAL_Cursor16 *cursor;
static S3TrioLayout expected;
static volatile unsigned suspends,replays,wait_cursor,wait_layout,replay_retries;
static volatile unsigned syncing;
static unsigned rearm_errors,post_layout_errors;
static volatile unsigned engine_abandoned,engine_need_callback;
static volatile unsigned engine_captures;

void pal_s3_vdd_bind_cursor(PAL_Cursor16 *c) { cursor=c; }

/* Ignore the bank bits only; they legitimately change between DDI calls.
 * Never replay packed bytes through a DOS planar/text aperture. */
static int layout_ready(void)
{
    S3TrioLayout l;
    if (!s3trio_snapshot_layout(&owner->card,&l)) return 0;
    return (!owner->card.engine.prepared ||
            ((l.cr40&1u) && (l.cr50&0xf1u)==0x40u)) &&
        (l.misc&1u)==(expected.misc&1u) && l.height==expected.height && l.stride==expected.stride &&
        l.cr0c==expected.cr0c && l.cr0d==expected.cr0d &&
        l.cr13==expected.cr13 && l.cr31==expected.cr31 &&
        (l.cr35&0xf0u)==(expected.cr35&0xf0u) &&
        l.cr3a==expected.cr3a && l.cr43==expected.cr43 &&
        (l.cr51&0xf3u)==(expected.cr51&0xf3u) &&
        l.cr53==expected.cr53 && l.cr58==expected.cr58 &&
        l.cr67==expected.cr67 && l.cr69==expected.cr69 &&
        l.seq2==expected.seq2 && l.seq4==expected.seq4 &&
        l.gc0==expected.gc0 && l.gc1==expected.gc1 &&
        l.gc3==expected.gc3 && l.gc4==expected.gc4 &&
        l.gc5==expected.gc5 && l.gc6==expected.gc6 && l.gc8==expected.gc8;
}
/* Engine port access can invoke OEM VDD trapping. Detect changed
 * mapping before touching VRAM or publishing resumed physical output. */
static int post_engine_layout_ready(void)
{
    if (!owner->card.engine.stage || layout_ready()) return 1;
    ++post_layout_errors;
    return 0;
}
static int hold_cursor(void)
{
    return !cursor || pal_cursor16_try_hold_idle(cursor);
}
static void release_cursor(void)
{
    if (cursor) --cursor->draw_depth;
}
static void pause_output(void)
{
    if (!backing.device) return;
    if (backing.online) ++suspends;
    pal_screen_backing_suspend(&backing);
    if (owner->card.engine.submitted) engine_need_callback=1;
    s3trio_pause_engine(&owner->card);
    if (backing.active) owner->host.defer_palette=1;
}

/* Task context only: the VDD has finished mode and memory restoration,
 * and any interrupted renderer/cursor operation has reached an idle
 * boundary. An unavailable guard or layout is not a failed mode callback.
 * Leave RAM authoritative, then try again at an ordinary DDI boundary. */
void pal_s3_vdd_sync(void)
{
    unsigned epoch,shadow_epoch;
    if (!armed || !registered || !owner || !foreground || borrowed ||
        restoring || restore_failed || syncing || engine_need_callback || !backing.active || backing.online) return;
    syncing=1;
    if (!hold_cursor()) { ++wait_cursor; syncing=0; return; }
    epoch=event_epoch; shadow_epoch=backing.epoch;
    if (!layout_ready()) ++wait_layout;
    else if (foreground && !borrowed && !restoring && !restore_failed &&
             event_epoch==epoch) {
        owner->card.bank_valid=0;
        /* No enhanced command port access at a task boundary. The
         * private mode callback initializes the engine before 0D;
         * a temporary register loan without a callback uses software. */
        if (event_epoch!=epoch || !foreground || borrowed ||
                   !post_engine_layout_ready() ||
                   !pal_s3_session_replay_palette(owner) ||
                   event_epoch!=epoch || !foreground || borrowed ||
                   !post_engine_layout_ready() ||
                   !pal_screen_backing_resume(&backing,shadow_epoch) ||
                   event_epoch!=epoch || !foreground || borrowed ||
                   !post_engine_layout_ready()) {
            ++replay_retries;
            pause_output();
        } else {
            owner->host.defer_palette=0;
            ++replays;
            s3trio_publish_engine(&owner->card);
            if (event_epoch!=epoch || !foreground || borrowed) pause_output();
        }
        owner->card.bank_valid=0;
    }
    release_cursor();
    syncing=0;
}

static int begin(PAL_S3Session *s)
{
    unsigned rc;
    if (!s || owner || attempted || hook || assisted) return 0;
    pal_boottrace("S3 VDD LOOKUP ENTER");
    if (!pal_s3_vdd_lookup()) {
        pal_boottrace("S3 VDD LOOKUP FAIL");
        return 0;
    }
    pal_boottrace("S3 VDD LOOKUP OK");
    rc=pal_hook_install();
    pal_boottrace_hex("S3 VDD HOOK",rc);
    if (rc!=1u) {
        /* An uncertain vector remains resident but disarmed; do not retry. */
        if (rc==2u) hook=1;
        return 0;
    }
    hook=1;
    owner=s; foreground=1; borrowed=restoring=restore_failed=0;
    pal_boottrace("S3 VDD ASSIST ENTER");
    rc=pal_s3_vdd_assist(1);
    assisted=1; /* The donor proceeds regardless of the returned AL. */
    pal_boottrace_hex("S3 VDD ASSIST AL",rc);
    return 1;
}
static int register_screen(PAL_S3Session *s)
{
    unsigned rc;
    if (s!=owner || !s->host.running || !s->card.active || attempted)
        return 0;
    attempted=1;
    if (!s3trio_snapshot_layout(&s->card,&expected) ||
        !pal_screen_backing_prepare(&backing,&s->host.device,
                                    pal_s3_backing_alloc,pal_s3_backing_free)) {
        pal_boottrace("S3 VDD BACKING PREPARE FAIL");
        return 0;
    }
    pal_boottrace_hex("S3 VDD BACKING BLOCKS",backing.count);
    armed=1;
    pal_boottrace("S3 VDD REGISTER 0A ENTER");
    rc=pal_s3_vdd_register();
    pal_boottrace_hex("S3 VDD REGISTER 0A RESULT",rc);
    if (!rc || restore_failed) {
        armed=0;
        return 0;
    }
    registered=1;
    return 1;
}
static int capture(void)
{
    unsigned epoch;
    pal_boottrace("S3 VDD CAPTURE 0D ENTER");
    capturing=1;
    pal_s3_vdd_capture(0);
    capturing=0;
    pal_boottrace("S3 VDD CAPTURE 0D RETURN");
    if (restore_failed || !registered || !foreground || borrowed) return 0;
    /* Preserve the v0192/v0193 order: register, bank isolation smoke,
     * capture canonical state, THEN touch the aperture for shadow seed.
     * The OEM installs its private GP fault hook during registration. */
    pal_boottrace("S3 VDD SHADOW SEED ENTER");
    epoch=backing.epoch;
    if (!layout_ready() || !foreground || borrowed ||
        !pal_screen_backing_activate(&backing,epoch) ||
        epoch!=backing.epoch || !foreground || borrowed) {
        pal_boottrace("S3 VDD SHADOW SEED FAIL");
        return 0;
    }
    owner->card.bank_valid=0;
    owner->card.engine.mirror=pal_screen_backing_mirror(&backing);
    pal_boottrace("S3 VDD SHADOW READY");
    return 1;
}
/* Startup smoke is the first point at which we know that the engine
 * and physical packed aperture work together. Capture that mode too. */
static int capture_engine(void)
{
    if (!armed || !registered || !owner || !foreground || borrowed ||
        !backing.online || !s3trio_engine_capture_mode(&owner->card)) return 0;
    capturing=1;
    pal_s3_vdd_capture(1);
    capturing=0;
    ++engine_captures;
    pal_boottrace("S3 ENGINE CAPTURE RETURN");
    return foreground && !borrowed && backing.online && layout_ready();
}
static void report(void)
{
    pal_boottrace_hex("S3 VDD BG",pal_hook_read(PAL_HOOK_BG));
    pal_boottrace_hex("S3 VDD FG",pal_hook_read(PAL_HOOK_FG));
    pal_boottrace_hex("S3 VDD SAVE",pal_hook_read(PAL_HOOK_SAVE));
    pal_boottrace_hex("S3 VDD RESTORE",pal_hook_read(PAL_HOOK_RESTORE));
    pal_boottrace_hex("S3 VDD FOCUS",pal_hook_read(PAL_HOOK_FOCUS));
    pal_boottrace_hex("S3 VDD RESTORE CALLS",restore_calls);
    pal_boottrace_hex("S3 VDD RESTORE CAPTURES",restore_captures);
    pal_boottrace_hex("S3 VDD RESTORE ERRORS",restore_errors);
    pal_boottrace_hex("S3 VDD SCREEN SUSPENDS",suspends);
    pal_boottrace_hex("S3 VDD SCREEN REPLAYS",replays);
    pal_boottrace_hex("S3 VDD SCREEN WAIT CURSOR",wait_cursor);
    pal_boottrace_hex("S3 VDD SCREEN WAIT LAYOUT",wait_layout);
    pal_boottrace_hex("S3 VDD SCREEN RETRIES",replay_retries);
    pal_boottrace_hex("S3 VDD SCREEN ONLINE",backing.online);
    pal_boottrace_hex("S3 VDD ENGINE REARM ERRORS",rearm_errors);
    pal_boottrace_hex("S3 VDD ENGINE CAPTURES",engine_captures);
    pal_boottrace_hex("S3 VDD ENGINE ABANDONED",engine_abandoned);
    pal_boottrace_hex("S3 VDD ENGINE NEED CALLBACK",engine_need_callback);
    pal_boottrace_hex("S3 VDD ENGINE POST LAYOUT ERRORS",post_layout_errors);
    if (owner) {
        pal_boottrace_hex("S3 VDD ENGINE REARMS",owner->card.engine.rearms);
        pal_boottrace_hex("S3 VDD ENGINE ENABLED",owner->card.engine.enabled);
        pal_boottrace_hex("S3 VDD ENGINE PREPARED",owner->card.engine.prepared);
        pal_boottrace_hex("S3 VDD ENGINE FAULT",owner->card.engine.fault);
        pal_boottrace_hex("S3 VDD ENGINE FILLS HI",(unsigned)(owner->card.engine.fills>>16));
        pal_boottrace_hex("S3 VDD ENGINE FILLS LO",(unsigned)owner->card.engine.fills);
        pal_boottrace_hex("S3 VDD ENGINE BLITS HI",(unsigned)(owner->card.engine.blits>>16));
        pal_boottrace_hex("S3 VDD ENGINE BLITS LO",(unsigned)owner->card.engine.blits);
    }
}
int pal_s3_vdd_trace_pending(void)
{
    return armed && foreground && !borrowed && !restoring &&
           (event_epoch!=traced_epoch || replays!=traced_replays);
}
void pal_s3_vdd_trace_live(void)
{
    if (!pal_s3_vdd_trace_pending()) return;
    traced_epoch=event_epoch; traced_replays=replays;
    pal_boottrace("S3 VDD SWITCH SNAPSHOT");
    report();
    if (owner && !restore_failed) pal_s3_session_report_layout(owner);
}
static void end(void)
{
    unsigned rc;
    armed=0; registered=0; cursor=0;
    /* Retain the assembly state and callback itself. 4007h reverses
     * assisted save/restore, not the private state registration. */
    if (assisted) {
        pal_boottrace("S3 VDD ASSIST OFF ENTER");
        (void)pal_s3_vdd_assist(0);
        assisted=0;
        pal_boottrace("S3 VDD ASSIST OFF RETURN");
    }
    if (hook) {
        rc=pal_hook_remove();
        pal_boottrace_hex("S3 VDD HOOK REMOVE",rc);
        if (rc==1u) hook=0;
    }
    if (attempted) report();
    if (owner) owner->card.engine.mirror=0;
    pal_screen_backing_release(&backing);
    if (owner) owner->host.defer_palette=0;
    owner=0;
}
static const PAL_S3VddOps ops={begin,register_screen,capture,end,capture_engine};
const PAL_S3VddOps *pal_s3_vdd_native_ops(void) { return &ops; }
int pal_s3_vdd_cursor_ready(void)
{
    return !armed || (foreground && !borrowed && !restoring && !restore_failed && backing.online);
}
/* Only the OEM mode callback owns enhanced-port reinitialization.
 * If the engine damages layout without a timeout, use the same
 * callback's BIOS+software recovery before returning to the VDD. */
static int restore_mode(void)
{
    S3TrioState *s=&owner->card;
    if (!pal_s3_session_resume(owner)) return 0;
    if (s->engine.stage && !engine_abandoned) {
        if (!s3trio_rearm_engine(s,&owner->host.device) ||
            !s3trio_engine_capture_mode(s) || !layout_ready()) {
            ++rearm_errors;
            s3trio_pause_engine(s);
            if (s->engine.fault) return 0;
            engine_abandoned=1;
            if (!pal_s3_session_resume(owner) || !layout_ready()) return 0;
        }
    }
    engine_need_callback=0;
    return 1;
}
void PAL_S3_VDD_CALL pal_s3_vdd_restore_event(void)
{
    if (!armed || !owner || restoring || restore_failed) return;
    restoring=1;
    if (registered) pause_output();
    ++restore_calls;
    if (!restore_mode()) {
        ++restore_errors;
        restore_failed=1;
        owner->card.active=0;
        owner->card.bank_valid=0;
    } else if (registered && !capturing) {
        capturing=1;
        pal_s3_vdd_capture(owner->card.engine.prepared);
        capturing=0;
        ++restore_captures;
        if (owner->card.engine.prepared) ++engine_captures;
        owner->card.bank_valid=0;
    }
    ++event_epoch;
    restoring=0;
}
void PAL_S3_VDD_CALL pal_s3_vdd_notify(unsigned event)
{
    if (!armed || !owner) return;
    switch (event) {
    case 0x4001u: foreground=0; pause_output(); break;
    case 0x4002u: foreground=1; borrowed=0; break;
    case 0x4005u: borrowed=1; pause_output(); break;
    case 0x4006u: borrowed=0; break;
    default: return;
    }
    /* No reads, writes, palette or cursor claim at the notification.
     * The 1000ms outgoing deadline is independent of framebuffer size.
     * Only the private VDD callback performs mode restoration here. */
    owner->card.bank_valid=0;
    ++event_epoch;
}
#else
/* Host syntax/link only. Never pretend a real VDD was registered. */
const PAL_S3VddOps *pal_s3_vdd_native_ops(void) { return 0; }
int pal_s3_vdd_cursor_ready(void) { return 1; }
void pal_s3_vdd_bind_cursor(PAL_Cursor16 *c) { (void)c; }
void pal_s3_vdd_sync(void) {}
int pal_s3_vdd_trace_pending(void) { return 0; }
void pal_s3_vdd_trace_live(void) {}
void pal_s3_vdd_restore_event(void) {}
void pal_s3_vdd_notify(unsigned event) { (void)event; }
#endif
