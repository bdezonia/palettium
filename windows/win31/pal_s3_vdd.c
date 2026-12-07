#include "pal_s3_vdd.h"
#include "pal_boottrace.h"
#if (defined(__WATCOMC__) && !defined(__386__)) || defined(PAL_S3_VDD_HOST_TEST)
#include "pal_hook.h"

unsigned PAL_S3_VDD_CALL pal_s3_vdd_lookup(void);
unsigned PAL_S3_VDD_CALL pal_s3_vdd_assist(unsigned enable);
unsigned PAL_S3_VDD_CALL pal_s3_vdd_register(void);
void PAL_S3_VDD_CALL pal_s3_vdd_capture(void);

/* Callback data lives in the fixed/preloaded DISPLAY module, never in
 * an Enable stack frame. The VDD has no demonstrated unregister service:
 * prohibit another registration in this Windows boot even after failure. */
static PAL_S3Session * volatile owner;
static volatile unsigned armed,foreground=1u,borrowed,restoring,restore_failed;
static volatile unsigned restore_calls,restore_errors,restore_captures;
static volatile unsigned event_epoch;
static unsigned traced_epoch;
static volatile unsigned registered,capturing;
static unsigned attempted,hook,assisted;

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
    pal_boottrace("S3 VDD CAPTURE 0D ENTER");
    capturing=1;
    pal_s3_vdd_capture();
    capturing=0;
    pal_boottrace("S3 VDD CAPTURE 0D RETURN");
    return !restore_failed;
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
}
int pal_s3_vdd_trace_pending(void)
{
    return armed && foreground && !borrowed && !restoring && event_epoch!=traced_epoch;
}
void pal_s3_vdd_trace_live(void)
{
    if (!pal_s3_vdd_trace_pending()) return;
    traced_epoch=event_epoch;
    pal_boottrace("S3 VDD SWITCH SNAPSHOT");
    report();
    if (owner && !restore_failed) pal_s3_session_report_layout(owner);
}
static void end(void)
{
    unsigned rc;
    armed=0; owner=0; registered=0;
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
}
static const PAL_S3VddOps ops={begin,register_screen,capture,end};
const PAL_S3VddOps *pal_s3_vdd_native_ops(void) { return &ops; }
int pal_s3_vdd_cursor_ready(void)
{
    return !armed || (foreground && !borrowed && !restoring && !restore_failed);
}
void PAL_S3_VDD_CALL pal_s3_vdd_restore_event(void)
{
    if (!armed || !owner || restoring || restore_failed) return;
    restoring=1;
    ++restore_calls;
    if (!pal_s3_session_resume(owner)) {
        ++restore_errors;
        restore_failed=1;
        owner->card.active=0;
        owner->card.bank_valid=0;
    } else if (registered && !capturing) {
        /* The native OEM callback finishes with private service 0D.
         * Refresh captured registers before returning to VDD memory
         * restoration. Never recurse into an in-progress capture. */
        capturing=1;
        pal_s3_vdd_capture();
        capturing=0;
        ++restore_captures;
        owner->card.bank_valid=0;
    }
    ++event_epoch;
    restoring=0;
}
void PAL_S3_VDD_CALL pal_s3_vdd_notify(unsigned event)
{
    if (!armed || !owner) return;
    switch (event) {
    case 0x4001u: foreground=0; break;
    case 0x4002u: foreground=1; borrowed=0; break;
    case 0x4005u: borrowed=1; break;
    case 0x4006u: borrowed=0; break;
    default: return;
    }
    /* 4005/6 describe a temporary hardware loan, distinct from a full
     * VM switch. Suspend timer aperture access across both boundaries.
     * Invalidate bank assumptions on either side of a transfer. */
    owner->card.bank_valid=0;
    ++event_epoch;
}
#else
/* Host syntax/link only. Never pretend a real VDD was registered. */
const PAL_S3VddOps *pal_s3_vdd_native_ops(void) { return 0; }
int pal_s3_vdd_cursor_ready(void) { return 1; }
int pal_s3_vdd_trace_pending(void) { return 0; }
void pal_s3_vdd_trace_live(void) {}
void pal_s3_vdd_restore_event(void) {}
void pal_s3_vdd_notify(unsigned event) { (void)event; }
#endif
