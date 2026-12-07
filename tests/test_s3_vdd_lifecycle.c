/* Native C bridge with stand-in resident ABI and hook. Run each scenario
 * in a fresh process to model the one-registration-per-Windows-boot rule.
 * These are not emulated VMM calls or an assembly execution test. */
#include <stdio.h>
#include <stdlib.h>
#include "pal_s3_vdd.h"
#include "pal_hook.h"
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL VDD line %d: %s\n",__LINE__,#x); return 1; } } while (0)
static unsigned scenario,lookup,install,assist_on,assist_off,reg,capt,remove_count,resumes;
static unsigned errors,layouts,trace_snapshots,trace_captures;
static PAL_S3Session session;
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
    if (!assist_on || assist_off || !session.host.running) ++errors;
    if (scenario==5u) pal_s3_vdd_restore_event();
    return scenario!=4u;
}
void pal_s3_vdd_capture(void)
{
    ++capt;
    if (!reg || assist_off) ++errors;
    if (scenario==6u || capt>1u) pal_s3_vdd_restore_event();
}
int pal_s3_session_resume(PAL_S3Session *s)
{
    ++resumes;
    if (s!=&session || pal_s3_vdd_cursor_ready()) ++errors;
    /* An accidental nested invocation must not enter the hardware again. */
    pal_s3_vdd_restore_event();
    return scenario!=5u && scenario!=6u && scenario!=7u;
}
void pal_s3_session_report_layout(PAL_S3Session *s)
{
    ++layouts;
    if (s!=&session) ++errors;
}
int main(int argc,char **argv)
{
    const PAL_S3VddOps *ops=pal_s3_vdd_native_ops();
    CHECK(argc==2 && ops!=0);
    scenario=(unsigned)atoi(argv[1]);
    CHECK(pal_s3_vdd_cursor_ready());
    pal_s3_vdd_notify(0x4001u);
    pal_s3_vdd_restore_event();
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
    if (scenario==4u || scenario==5u) {
        CHECK(!ops->register_screen(&session));
        CHECK(reg==1u && resumes==(scenario==5u));
    } else {
        CHECK(ops->register_screen(&session) && reg==1u);
        CHECK(!ops->register_screen(&session) && reg==1u);
        CHECK(ops->capture()==(scenario!=6u));
        CHECK(capt==1u);
        if (scenario!=6u) {
            pal_s3_vdd_notify(0x4001u);
            CHECK(!pal_s3_vdd_cursor_ready() && !pal_s3_vdd_trace_pending());
            pal_s3_vdd_notify(0x4002u);
            CHECK(pal_s3_vdd_cursor_ready() && !session.card.bank_valid);
            session.card.bank_valid=1;
            pal_s3_vdd_notify(0x4005u);
            CHECK(!session.card.bank_valid && !pal_s3_vdd_cursor_ready() &&
                  !pal_s3_vdd_trace_pending());
            session.card.bank_valid=1;
            pal_s3_vdd_notify(0x4006u);
            CHECK(!session.card.bank_valid && pal_s3_vdd_cursor_ready());
            pal_s3_vdd_restore_event();
            CHECK(resumes==1u);
            CHECK(capt==(scenario==7u?1u:2u));
            CHECK(pal_s3_vdd_cursor_ready()==(scenario!=7u));
            CHECK(pal_s3_vdd_trace_pending());
            pal_s3_vdd_trace_live();
            CHECK(!pal_s3_vdd_trace_pending());
            CHECK(layouts==(scenario!=7u));
            CHECK(trace_snapshots==1u && trace_captures==(scenario!=7u));
            pal_s3_vdd_trace_live();
            CHECK(layouts==(scenario!=7u) && trace_snapshots==1u);
        }
        if (scenario==6u || scenario==7u) {
            CHECK(!session.card.active);
            pal_s3_vdd_restore_event();
            CHECK(resumes==1u);
        }
    }
    ops->end();
    CHECK(assist_off==1u && remove_count==1u && pal_s3_vdd_cursor_ready());
    {
        unsigned old=resumes;
        pal_s3_vdd_notify(0x4001u);
        pal_s3_vdd_restore_event();
        CHECK(resumes==old && pal_s3_vdd_cursor_ready());
    }
    CHECK(!ops->begin(&session) && lookup==1u && reg==1u);
    CHECK(!errors);
    return 0;
}
