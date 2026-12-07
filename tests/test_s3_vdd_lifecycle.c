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
static unsigned errors,layouts,trace_snapshots,trace_captures;
static PAL_S3Session session;
static PAL_Cursor16 cursor;
static rg_u8 vram[307200],original[307200],transfer[64];
static unsigned allocs,frees,reads,writes,palettes,invalid_layout;
static rg_u8 read_byte(void *ctx,rg_offset off)
{ (void)ctx; ++reads; return vram[off]; }
static void write_byte(void *ctx,rg_offset off,rg_u8 value)
{ (void)ctx; ++writes; vram[off]=value; }
static void read_block(void *ctx,rg_offset off,rg_u8 *p,unsigned n)
{ (void)ctx; ++reads; memcpy(p,vram+off,n); }
static void write_block(void *ctx,rg_offset off,const rg_u8 *p,unsigned n)
{ (void)ctx; ++writes; memcpy(vram+off,p,n); }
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
    if (c->draw_depth || c->composing) return 0;
    c->draw_depth=1;
    return 1;
}
int s3trio_snapshot_layout(S3TrioState *s,S3TrioLayout *l)
{
    if (!s->active) return 0;
    memset(l,0,sizeof(*l));
    l->height=480; l->stride=640; l->cr13=80;
    l->gc5=invalid_layout?0:0x40;
    return 1;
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
        CHECK(ops->capture()==(scenario!=6u));
        CHECK(capt==1u);
        if (scenario!=6u) {
            pal_s3_vdd_notify(0x4001u);
            CHECK(!pal_s3_vdd_cursor_ready() && !pal_s3_vdd_trace_pending());
            CHECK(reads==10 && !writes && session.host.defer_palette && !cursor.draw_depth);
            pal_s3_vdd_notify(0x4001u); /* no double capture */
            CHECK(reads==10);
            memset(vram,0x77,131072); /* DOS text overwrites first two banks */
            CHECK(rg_read_byte(&session.host.device,65535)==original[65535]);
            memset(transfer,0xa5,sizeof(transfer));
            session.host.device.write_block(session.host.device.vram_context,65510,transfer,sizeof(transfer));
            memcpy(original+65510,transfer,sizeof(transfer));
            memset(transfer,0,sizeof(transfer));
            session.host.device.read_block(session.host.device.vram_context,65510,transfer,sizeof(transfer));
            CHECK(!memcmp(transfer,original+65510,sizeof(transfer)));
            CHECK(rg_put_pixel(&session.host.device,639,479,0x51));
            original[307199]=0x51;
            CHECK(reads==10 && writes==0);
            if (scenario==9u) invalid_layout=1;
            pal_s3_vdd_notify(0x4002u);
            if (scenario==9u) {
                CHECK(!pal_s3_vdd_cursor_ready() && !writes && !palettes);
                CHECK(!session.card.active && session.host.defer_palette);
                ops->end();
                CHECK(frees==allocs && !writes);
                return 0;
            }
            CHECK(!memcmp(vram,original,sizeof(vram)) && writes==10);
            CHECK(palettes==1 && !session.host.defer_palette && !cursor.draw_depth);
            CHECK(session.host.device.read_block==read_block && session.host.device.write_block==write_block);
            pal_s3_vdd_notify(0x4002u); /* no double replay */
            CHECK(writes==10 && palettes==1);
            /* Fresh capture on the next ownership cycle, not stale RAM. */
            vram[0]=original[0]=0x42;
            pal_s3_vdd_notify(0x4001u);
            CHECK(reads==20 && session.host.defer_palette);
            memset(vram,0,sizeof(vram));
            pal_s3_vdd_notify(0x4002u);
            CHECK(!memcmp(vram,original,sizeof(vram)) && writes==20 && palettes==2);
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
    CHECK(frees==allocs);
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
