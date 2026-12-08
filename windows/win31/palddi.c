/* Palettium Win16 GDI entry-point staging implementation.
 * Compiled as a Win16 object only. NOT AN INSTALLABLE DISPLAY DRIVER.
 * Shared drawing/DDI marshaling is card-agnostic; native mode changes are
 * delegated to the existing ET4000AX session and Win16 platform bridge.
 * Enable(style=0) is blocked until mandatory display services are ready.
 */
/* SDK names sometimes overlap Win16 display-DDI exports. */
#define Control PalWinApiControl
#define EnumDFonts PalWinApiEnumDFonts
#define EnumObj PalWinApiEnumObj
#define GetCharWidth PalWinApiGetCharWidth
#define DeviceBitmap PalWinApiDeviceBitmap
#define DeviceBitmapBits PalWinApiDeviceBitmapBits
#define CreateDIBitmap PalWinApiCreateDIBitmap
#define FastBorder PalWinApiFastBorder
#define SetAttribute PalWinApiSetAttribute
#define Inquire PalWinApiInquire
#define SetCursor PalWinApiSetCursor
#define MoveCursor PalWinApiMoveCursor
#define CheckCursor PalWinApiCheckCursor
#define ExtTextOut PalWinApiExtTextOut
#define StrBlt PalWinApiStrBlt
#define RealizeObject PalWinApiRealizeObject
#define BitBlt PalWinApiBitBlt
#define ColorInfo PalWinApiColorInfo
#define ScanLR PalWinApiScanLR
#define SetPalette PalWinApiSetPalette
#define GetPalette PalWinApiGetPalette
#define SetPalTrans PalWinApiSetPalTrans
#define GetPalTrans PalWinApiGetPalTrans
#define UpdateColors PalWinApiUpdateColors
#include <windows.h>
#undef Control
#undef EnumDFonts
#undef EnumObj
#undef GetCharWidth
#undef DeviceBitmap
#undef DeviceBitmapBits
#undef CreateDIBitmap
#undef FastBorder
#undef SetAttribute
#undef Inquire
#undef SetCursor
#undef MoveCursor
#undef CheckCursor
#undef ExtTextOut
#undef StrBlt
#undef RealizeObject
#undef BitBlt
#undef ColorInfo
#undef ScanLR
#undef SetPalette
#undef GetPalette
#undef SetPalTrans
#undef GetPalTrans
#undef UpdateColors
#include <dos.h>
#include "pal_ddl_blit.h"
#include "pal_enable.h"
#include "pal_et4k_win16.h"
#ifdef PAL_WIN31_S3
#include "pal_s3_session.h"
#include "pal_s3_vdd.h"
#endif
#include "pal_vdd.h"
#include "pal_objects.h"
#include "pal_ddi_objects.h"
#include "pal_ddi_bind.h"
#include "pal_ddi_output.h"
#include "rg_gdi_blit.h"
#include "rg_gdi_rop.h"
#include "rg_gdi_text.h"
#include "pal_font16.h"
#include "pal_cursor16.h"
#include "pal_trial_gate.h"
#include "pal_boottrace.h"
#ifdef PAL_WIN31_ENH_HOOK
#include "pal_hook.h"
#include "pal_switch.h"
#ifdef PAL_WIN31_NATIVE_REPAINT
#include "pal_repaint.h"
#endif
#endif

static PAL_ScreenHost *pal_active_host = 0;
/* v0085: a separate combined build chooses the validated mode path at
 * Enable(style=0). Existing single-mode variants retain their gates. */
#ifdef PAL_WIN31_UNIFIED
static unsigned pal_unified_enhanced;
/* Diagnostic route: 0 startup only, 1 passive hook, 2 native repaint.
 * Keep all authorization gates and OEM VDD/grabber checks unchanged. */
static unsigned pal_enh_runtime=2u;
#define PAL_ENH_RUNTIME pal_enh_runtime
#define PAL_ENH_ACTIVE (pal_unified_enhanced != 0u)
#elif defined(PAL_WIN31_ENH_STARTUP)
#define PAL_ENH_ACTIVE 1
#ifdef PAL_WIN31_NATIVE_REPAINT
#define PAL_ENH_RUNTIME 2u
#elif defined(PAL_WIN31_ENH_HOOK)
#define PAL_ENH_RUNTIME 1u
#else
#define PAL_ENH_RUNTIME 0u
#endif
#else
#define PAL_ENH_ACTIVE 0
#define PAL_ENH_RUNTIME 0u
#endif

/* A FAR offset must not wrap when indexing an entire object. This is
 * arithmetic preflight, not proof of selector validity or access rights. */
static int pal_far_range(PAL_U16 offset, PAL_U32 bytes)
{
    return bytes <= 65536UL - (PAL_U32)offset;
}
#define PAL_FAR_FITS(pointer, bytes) \
    ((pointer) && pal_far_range((PAL_U16)FP_OFF(pointer), (PAL_U32)(bytes)))
static PAL_U32 pal_operand_token(LPVOID p)
{
    (void)p; /* Host syntax stubs may ignore the pointer argument. */
    return pal_ddi_far_token((PAL_U16)FP_SEG(p),(PAL_U16)FP_OFF(p));
}
#if defined(PAL_WIN31_BOOTTRACE)
/* Keep boot/shutdown and bounded failure diagnostics even when detailed
 * rendering traces are disabled. Do not compile out BOOTTRACE: the
 * experimental Enhanced recovery path currently depends on it. */
static unsigned pal_render_trace = 1u;
/* Explicit diagnostic override for a late-session freeze. No IRQ logging. */
static unsigned pal_hang_trace;
/* Separate bounded task-context samples, independent of startup traces. */
static unsigned pal_pixel_trace;
#define PAL_POINT_OPS 3u
#define PAL_POINT_KINDS 6u
static unsigned pal_point_samples[PAL_POINT_OPS][PAL_POINT_KINDS];
static unsigned pal_point_error_samples[PAL_POINT_OPS][PAL_POINT_KINDS];
static volatile unsigned pal_point_calls[PAL_POINT_OPS][PAL_POINT_KINDS];
static volatile unsigned pal_point_failures[PAL_POINT_OPS][PAL_POINT_KINDS];
/* Temporary, bounded task-side tracing of small DDB operations. */
#define PAL_MASK_TRACE_MAX 192u
static unsigned pal_mask_trace, pal_mask_serial, pal_mask_dropped;
/* Independent budget for small control glyph transfers, not cursor masks. */
#define PAL_CONTROL_TRACE_MAX 256u
static unsigned pal_control_trace, pal_control_serial, pal_control_dropped;
/* Save tracing is independent of startup resource and drawing traces. */
#define PAL_SAVE_TRACE_MAX 64u
static unsigned pal_save_trace, pal_save_serial, pal_save_dropped;
static unsigned pal_save_palette_calls, pal_save_color_calls;
/* Distinct color states, separate budgets per DDI. Task-side only. */
#define PAL_DRAW_TRACE_KINDS 7u
#define PAL_DRAW_TRACE_MAX 128u
static unsigned pal_draw_trace;
/* Opt-in aggregate geometry/return trace. Exact keys, separate bounded
 * tables; no I/O during drawing and no pixel sampling. */
#define PAL_OP_KINDS 3u
#define PAL_OP_MAX 96u
#define PAL_OP_FIELDS 8u
typedef struct PAL_OpRecord {
    PAL_U16 key[PAL_OP_FIELDS];
    PAL_U16 calls;
} PAL_OpRecord;
static unsigned pal_op_trace, pal_op_used[PAL_OP_KINDS];
static unsigned pal_op_dropped[PAL_OP_KINDS];
static PAL_OpRecord pal_op_records[PAL_OP_KINDS][PAL_OP_MAX];
/* Task-side diagnostics. Ordinary C calls use the driver build model. */
static void pal_op_dump(void);
static PAL_U32 pal_diag_hash(PAL_U32 h, PAL_U32 value)
{
    return (PAL_U32)((h^value)*16777619UL);
}
static PAL_U32 pal_diag_row(unsigned y,unsigned stride)
{
    return (PAL_U32)y*stride;
}
static int pal_diag_sample_large(long w,long h,unsigned step)
{
    return ((w+step-1)/step)*((h+step-1)/step)>2048L;
}
static unsigned pal_draw_count[PAL_DRAW_TRACE_KINDS];
static unsigned pal_draw_dropped[PAL_DRAW_TRACE_KINDS];
static PAL_U32 pal_draw_seen[PAL_DRAW_TRACE_KINDS][PAL_DRAW_TRACE_MAX];
static unsigned pal_ddi_trace_budget = 256u;
static unsigned pal_color_trace_budget = 24u;
#ifdef PAL_WIN31_ENH_HOOK
static void pal_hook_trace_live(void);
static void pal_hook_sync(void);
#endif
#ifdef PAL_WIN31_S3
static void pal_s3_trace_switch(void);
#endif
static int pal_ddi_trace_enter(const char *name)
{
#ifdef PAL_WIN31_S3
    pal_s3_trace_switch();
#endif
#ifdef PAL_WIN31_ENH_HOOK
    pal_hook_sync();
#ifdef PAL_WIN31_NATIVE_REPAINT
    if (pal_boottrace_suspended) return 0;
#endif
    pal_hook_trace_live(); /* independent of the ordinary DDI trace budget */
#endif
    if (pal_hang_trace) {
        pal_boottrace(name);
        return 1;
    }
    if (!pal_render_trace || !pal_ddi_trace_budget) return 0;
    --pal_ddi_trace_budget;
    pal_boottrace(name);
    return 1;
}
#endif

/* Persistent storage: GDI owns only the published 20-byte PDEVICE. */
#ifdef PAL_WIN31_S3
static PAL_S3Session pal_native_session;
#else
static PAL_ET4KSession pal_native_session;
#endif
static PAL_Win16Video pal_native_adapter;
#ifdef PAL_WIN31_UNIFIED
static PAL_VgaPlanarHardware pal_native_planar;
#endif
/* Driver-owned, persistent: never allocate a 4 KiB saved-under block
 * on the small Win16 stack. Used only after GDI publishes a screen host. */
static PAL_Cursor16 pal_win16_cursor;
#if defined(PAL_WIN31_S3) && defined(PAL_WIN31_BOOTTRACE)
static void pal_s3_trace_switch(void)
{
    pal_s3_vdd_sync();
    if (!pal_s3_vdd_trace_pending() ||
        !pal_cursor16_try_hold_idle(&pal_win16_cursor)) return;
    pal_s3_vdd_trace_live();
    --pal_win16_cursor.draw_depth;
}
#endif
/* Diagnostic only: leave the mouse mailbox and task-side compositing
 * active, but optionally suppress all work in the timer DDI. */
static unsigned pal_cursor_timer=1u;
/* Diagnostic isolation of scanline batching, independent of timer. */
static unsigned pal_cursor_scan_batch=1u;
#ifdef PAL_WIN31_ENH_HOOK
static volatile unsigned pal_hook_recovery_enabled;
static volatile unsigned pal_hook_recovered_fg;
/* The hook publishes only counters. Apply a new foreground epoch at the
 * next safe DDI/cursor boundary. Never call USER or log from a cursor IRQ.
 * The existing draw-depth guard excludes the timer compositor. */
static void pal_hook_sync(void)
{
    if (!pal_hook_recovery_enabled ||
        pal_hook_read(PAL_HOOK_FG)==pal_hook_recovered_fg) return;
    if (!pal_cursor16_try_hold_idle(&pal_win16_cursor)) return;
    if (pal_hook_read(PAL_HOOK_FOCUS)==2u)
        (void)pal_switch_resume(&pal_hook_recovered_fg,
            pal_hook_read(PAL_HOOK_FG),
            pal_active_host && pal_active_host->device.surface.format==RG_FMT_INDEX4 ?
                0 : &pal_native_session.card,
            &pal_win16_cursor);
    --pal_win16_cursor.draw_depth;
}
#ifdef PAL_WIN31_NATIVE_REPAINT
/* USER ordinal 275 is a FAR PASCAL procedure without arguments. Lookup
 * only during Enable, never inside the multiplex handler. The DDK allows
 * this special callback on foreground notification when USER permits it.
 * No direct USER import; no file trace from the callback or nested GDI. */
typedef void (FAR PASCAL *PAL_UserRepaint)(void);
static PAL_UserRepaint pal_user_repaint;
static PAL_Repaint pal_repaint;
/* Atomic exchange prevents a nested notification from claiming the same
 * epoch. Do not mask interrupts around USER calls. */
static volatile unsigned pal_repaint_dispatch;
#if defined(__WATCOMC__) && !defined(__386__)
static unsigned pal_repaint_lock(volatile unsigned *gate);
#pragma aux pal_repaint_lock = "mov ax,1" "xchg ax,[si]" \
    parm [si] value [ax] modify [ax];
#else
static unsigned pal_repaint_lock(volatile unsigned *gate)
{
    unsigned old=*gate;
    *gate=1;
    return old;
}
#endif
static void pal_native_repaint_try(void)
{
    unsigned fg,focus,ready;
    if (pal_repaint_lock(&pal_repaint_dispatch)) return;
    if (!pal_user_repaint || !pal_repaint.armed || pal_repaint.busy) goto done;
    focus=pal_hook_read(PAL_HOOK_FOCUS);
    fg=pal_hook_read(PAL_HOOK_FG);
    if (focus!=2u || fg==pal_repaint.last) goto done;
    if (!pal_repaint.blocked && !pal_boottrace_busy &&
        !pal_boottrace_suspended) pal_hook_sync();
    ready=!pal_boottrace_busy && !pal_boottrace_suspended &&
        !pal_win16_cursor.draw_depth && !pal_win16_cursor.composing &&
        pal_hook_recovery_enabled && pal_hook_recovered_fg==fg &&
        pal_hook_read(PAL_HOOK_FOCUS)==2u && pal_hook_read(PAL_HOOK_FG)==fg;
    if (!pal_repaint_claim(&pal_repaint,focus,fg,ready)) goto done;
    pal_boottrace_suspended=1;
    (*pal_user_repaint)();
    pal_boottrace_suspended=0;
    pal_repaint_finish(&pal_repaint);
done:
    pal_repaint_dispatch=0;
}
/* Resident assembly supplies driver DS and saves registers/flags. */
void PAL_HOOK_CALL pal_native_repaint_event(void)
{
    if (PAL_ENH_ACTIVE && PAL_ENH_RUNTIME==2u) pal_native_repaint_try();
}
static void pal_native_repaint_resolve(void)
{
    HMODULE user=GetModuleHandle("USER");
    pal_user_repaint=user ? (PAL_UserRepaint)GetProcAddress(user,
                                      (LPSTR)MK_FP(0,275u)) : 0;
    pal_boottrace(pal_user_repaint ? "NATIVE REPAINT RESOLVED" :
                                   "NATIVE REPAINT UNAVAILABLE");
}
static void pal_native_repaint_trace(void)
{
    pal_boottrace_hex("NATIVE REPAINT CALLS",pal_repaint.calls);
    pal_boottrace_hex("NATIVE REPAINT RETURNS",pal_repaint.completed);
    pal_boottrace_hex("NATIVE REPAINT DEFERRED",pal_repaint.deferred);
    pal_boottrace_hex("NATIVE REPAINT BLOCKED",pal_repaint.blocked);
    pal_boottrace_hex("NATIVE REPAINT DISABLES",pal_repaint.disables);
    pal_boottrace_hex("NATIVE REPAINT ENABLES",pal_repaint.enables);
}
#endif
#endif
#if defined(PAL_WIN31_ENH_HOOK) && defined(PAL_WIN31_BOOTTRACE)
/* Ordinary drawing context only. Never call this from cursor ISR entries,
 * UserRepaintDisable or the multiplex handler. Persist transitions before
 * the operator needs to exit Windows. Reads are individually atomic, not
 * a coherent multi-counter transaction. A task-side monitor is independent. */
static unsigned pal_hook_live_enabled;
static unsigned pal_hook_live_last[6];
static unsigned pal_hook_live_calls;
static unsigned pal_hook_live_seen;
static void pal_hook_trace_live(void)
{
    unsigned n,changed=0,values[6];
    if (!pal_hook_live_enabled) return;
#ifdef PAL_WIN31_NATIVE_REPAINT
    if (pal_boottrace_suspended || pal_boottrace_busy) return;
#endif
    for (n=0;n<6u;++n) {
        values[n]=pal_hook_read(n);
        if (values[n]!=pal_hook_live_last[n]) changed=1;
    }
    ++pal_hook_live_calls;
    if (!changed && pal_hook_live_seen &&
        (!pal_render_trace || pal_hook_live_calls<256u)) return;
    pal_hook_live_seen=1;
    pal_hook_live_calls=0;
    for (n=0;n<6u;++n) pal_hook_live_last[n]=values[n];
    pal_boottrace("HOOK LIVE SNAPSHOT");
    pal_boottrace_hex("HOOK LIVE BG",values[PAL_HOOK_BG]);
    pal_boottrace_hex("HOOK LIVE FG",values[PAL_HOOK_FG]);
    pal_boottrace_hex("HOOK LIVE SAVE",values[PAL_HOOK_SAVE]);
    pal_boottrace_hex("HOOK LIVE RESTORE",values[PAL_HOOK_RESTORE]);
    pal_boottrace_hex("HOOK LIVE FOCUS",values[PAL_HOOK_FOCUS]);
    pal_boottrace_hex("HOOK LIVE QUERY",values[PAL_HOOK_QUERY]);
    pal_boottrace_hex("HOOK RECOVERED FG",pal_hook_recovered_fg);
    pal_boottrace_hex("HOOK LIVE BANK VALID",pal_native_session.card.bank_valid);
    pal_boottrace_hex("HOOK LIVE READ BANK",pal_native_session.card.read_bank);
    pal_boottrace_hex("HOOK LIVE WRITE BANK",pal_native_session.card.write_bank);
#ifdef PAL_WIN31_NATIVE_REPAINT
    pal_native_repaint_trace();
#endif
}
#endif

/* Cursor entry points may run on interrupt stacks. Capture only bounded
 * scalar observations there. Flush from ordinary drawing or Disable,
 * never call DOS/KERNEL file services from a cursor entry point. */
#if defined(PAL_WIN31_BOOTTRACE)
static volatile unsigned pal_cursor_sets, pal_cursor_nulls;
static volatile unsigned pal_cursor_accepts, pal_cursor_rejects;
static volatile unsigned pal_cursor_moves, pal_cursor_checks;
/* Session-wide call counts, independent of the detailed trace budget.
 * These measure calls, not elapsed time or only successful draws. */
static volatile unsigned pal_perf_scan, pal_perf_rect, pal_perf_poly;
static volatile unsigned pal_perf_hint, pal_perf_other_output;
static volatile unsigned pal_perf_blt, pal_perf_text, pal_perf_pixel;
static volatile unsigned pal_perf_border, pal_perf_dib;
static volatile unsigned pal_cursor_header[6];
static volatile unsigned pal_cursor_header_seen;
static unsigned pal_cursor_trace_seen;
static unsigned pal_cursor_masks_logged, pal_cursor_mask_budget=8u;
static unsigned pal_cursor_raw_counts[4], pal_cursor_decoded_counts[4];
static unsigned pal_cursor_mask_mismatches;
/* Diagnostic history: distinguish a drawing-tool cursor from the last
 * arrow at shutdown. Bounded resident storage; no DOS/file I/O here.
 * Hash is over the accepted raw mask bytes (including row padding).
 * Header and mask population also participate in the key. */
#define PAL_CURSOR_HISTORY_MAX 16u
typedef struct PAL_CursorHistory {
    PAL_U32 hash;
    unsigned header[6], counts[4];
    unsigned calls, visible, scan_hidden, mismatches, first_op, last_op;
} PAL_CursorHistory;
static PAL_CursorHistory pal_cursor_history[PAL_CURSOR_HISTORY_MAX];
static unsigned pal_cursor_history_used, pal_cursor_history_overflow;
static void pal_cursor_history_record(const unsigned char *raw,unsigned need)
{
    PAL_U32 hash=2166136261UL;
    PAL_CursorHistory *entry;
    unsigned i,j;
    for (i=PAL_CURSOR16_HEADER;i<need;++i)
        hash=(PAL_U32)((hash ^ (PAL_U32)raw[i])*16777619UL);
    for (i=0;i<pal_cursor_history_used;++i) {
        entry=&pal_cursor_history[i];
        if (entry->hash!=hash) continue;
        for (j=0;j<6u;++j)
            if (entry->header[j]!=pal_cursor_header[j]) break;
        if (j!=6u) continue;
        for (j=0;j<4u;++j)
            if (entry->counts[j]!=pal_cursor_raw_counts[j]) break;
        if (j==4u) break;
    }
    if (i==pal_cursor_history_used) {
        if (i==PAL_CURSOR_HISTORY_MAX) {
            if (pal_cursor_history_overflow!=0xffffu)
                ++pal_cursor_history_overflow;
            return;
        }
        entry=&pal_cursor_history[pal_cursor_history_used++];
        entry->calls=entry->visible=entry->scan_hidden=entry->mismatches=0;
        entry->hash=hash;
        entry->first_op=pal_mask_serial;
        for (j=0;j<6u;++j) entry->header[j]=pal_cursor_header[j];
        for (j=0;j<4u;++j) entry->counts[j]=pal_cursor_raw_counts[j];
    }
    entry=&pal_cursor_history[i];
    entry->last_op=pal_mask_serial;
    if (entry->calls!=0xffffu) ++entry->calls;
    if (pal_win16_cursor.image.visible && entry->visible!=0xffffu)
        ++entry->visible;
    if (pal_win16_cursor.scan_hidden && entry->scan_hidden!=0xffffu)
        ++entry->scan_hidden;
    if (pal_cursor_mask_mismatches>entry->mismatches)
        entry->mismatches=pal_cursor_mask_mismatches;
}
/* Called only at ordinary task-time shutdown, not in cursor exports. */
static void pal_cursor_history_trace(void)
{
    unsigned i;
    const PAL_CursorHistory *entry;
    if (pal_op_trace) pal_op_dump();
    pal_boottrace_hex("MASK TRACE EVENTS",pal_mask_serial);
    pal_boottrace_hex("MASK TRACE DROPPED",pal_mask_dropped);
    pal_boottrace_hex("CONTROL TRACE EVENTS",pal_control_serial);
    pal_boottrace_hex("CONTROL TRACE DROPPED",pal_control_dropped);
    pal_boottrace_hex("SAVE TRACE EVENTS",pal_save_serial);
    pal_boottrace_hex("SAVE TRACE DROPPED",pal_save_dropped);
    if (pal_draw_trace) {
        unsigned k;
        for (k=0;k<PAL_DRAW_TRACE_KINDS;++k) {
            pal_boottrace_hex("DRAW TRACE KIND",k);
            pal_boottrace_hex("DRAW TRACE DISTINCT",pal_draw_count[k]);
            pal_boottrace_hex("DRAW TRACE DROPPED",pal_draw_dropped[k]);
        }
    }
    pal_boottrace_hex("CURSOR HISTORY COUNT",pal_cursor_history_used);
    pal_boottrace_hex("CURSOR HISTORY OVERFLOW",pal_cursor_history_overflow);
    for (i=0;i<pal_cursor_history_used;++i) {
        entry=&pal_cursor_history[i];
        pal_boottrace_hex("CURSOR HISTORY SHAPE",i+1u);
        pal_boottrace_hex("SHAPE HASH HI",(unsigned)(entry->hash>>16));
        pal_boottrace_hex("SHAPE HASH LO",(unsigned)(entry->hash&0xffffUL));
        pal_boottrace_hex("SHAPE HOT X",entry->header[0]);
        pal_boottrace_hex("SHAPE HOT Y",entry->header[1]);
        pal_boottrace_hex("SHAPE WIDTH",entry->header[2]);
        pal_boottrace_hex("SHAPE HEIGHT",entry->header[3]);
        pal_boottrace_hex("SHAPE STRIDE",entry->header[4]);
        pal_boottrace_hex("SHAPE COLOR",entry->header[5]);
        pal_boottrace_hex("SHAPE BLACK",entry->counts[0]);
        pal_boottrace_hex("SHAPE WHITE",entry->counts[1]);
        pal_boottrace_hex("SHAPE TRANSPARENT",entry->counts[2]);
        pal_boottrace_hex("SHAPE INVERT",entry->counts[3]);
        pal_boottrace_hex("SHAPE CALLS",entry->calls);
        pal_boottrace_hex("SHAPE IMMEDIATE VISIBLE",entry->visible);
        pal_boottrace_hex("SHAPE SCAN HIDDEN",entry->scan_hidden);
        pal_boottrace_hex("SHAPE MASK MISMATCHES",entry->mismatches);
        pal_boottrace_hex("SHAPE FIRST MASK OP",entry->first_op);
        pal_boottrace_hex("SHAPE LAST MASK OP",entry->last_op);
    }
}
static void pal_cursor_measure_masks(const unsigned char *raw,
                                     const RG_Cursor *image)
{
    unsigned x,y,b,a,v,n,raw_code,decoded_code;
    pal_cursor_mask_mismatches=0;
    for (n=0;n<4u;++n) {
        pal_cursor_raw_counts[n]=0;
        pal_cursor_decoded_counts[n]=0;
    }
    for (y=0;y<image->height;++y) for (x=0;x<image->width;++x) {
        b=0x80u>>(x&7u);
        n=y*4u+x/8u;
        a=(raw[PAL_CURSOR16_HEADER+n]&b)!=0;
        v=(raw[PAL_CURSOR16_HEADER+image->height*4u+n]&b)!=0;
        raw_code=a*2u+v;
        ++pal_cursor_raw_counts[raw_code];
        a=(image->and_bits[n]&b)!=0;
        v=(image->xor_bits[n]&b)!=0;
        decoded_code=a*2u+v;
        ++pal_cursor_decoded_counts[decoded_code];
        if (raw_code!=decoded_code) ++pal_cursor_mask_mismatches;
    }
}
static void pal_cursor_count(volatile unsigned *counter)
{
    if (*counter != 0xffffu) ++*counter;
}
static void pal_cursor_trace_snapshot(int force)
{
    unsigned state;
    if (!force && !pal_render_trace) return;
    state=(pal_cursor_sets?1u:0u) | (pal_cursor_accepts?2u:0u) |
          (pal_cursor_rejects?4u:0u) | (pal_cursor_moves?8u:0u) |
          (pal_cursor_checks?16u:0u) |
          (pal_win16_cursor.image.visible?32u:0u) |
          (pal_cursor_header_seen?64u:0u) | (pal_cursor_nulls?128u:0u);
    if (!force && !(state & ~pal_cursor_trace_seen) &&
        (!pal_cursor_mask_budget || pal_cursor_accepts==pal_cursor_masks_logged))
        return;
    pal_cursor_trace_seen |= state;
    if (pal_cursor_mask_budget && pal_cursor_accepts!=pal_cursor_masks_logged)
        --pal_cursor_mask_budget;
    pal_cursor_masks_logged=pal_cursor_accepts;
    pal_boottrace("CURSOR SNAPSHOT");
    pal_boottrace_hex("CURSOR SET CALLS",pal_cursor_sets);
    pal_boottrace_hex("CURSOR NULL CALLS",pal_cursor_nulls);
    pal_boottrace_hex("CURSOR ACCEPTS",pal_cursor_accepts);
    pal_boottrace_hex("CURSOR REJECTS",pal_cursor_rejects);
    pal_boottrace_hex("CURSOR MOVE CALLS",pal_cursor_moves);
    pal_boottrace_hex("CURSOR CHECK CALLS",pal_cursor_checks);
    if (pal_cursor_header_seen) {
        pal_boottrace_hex("CURSOR HOT X",pal_cursor_header[0]);
        pal_boottrace_hex("CURSOR HOT Y",pal_cursor_header[1]);
        pal_boottrace_hex("CURSOR WIDTH",pal_cursor_header[2]);
        pal_boottrace_hex("CURSOR HEIGHT",pal_cursor_header[3]);
        pal_boottrace_hex("CURSOR STRIDE",pal_cursor_header[4]);
        pal_boottrace_hex("CURSOR COLOR",pal_cursor_header[5]);
    }
    if (pal_cursor_accepts) {
        pal_boottrace_hex("CURSOR RAW BLACK",pal_cursor_raw_counts[0]);
        pal_boottrace_hex("CURSOR RAW WHITE",pal_cursor_raw_counts[1]);
        pal_boottrace_hex("CURSOR RAW TRANSPARENT",pal_cursor_raw_counts[2]);
        pal_boottrace_hex("CURSOR RAW INVERT",pal_cursor_raw_counts[3]);
        pal_boottrace_hex("CURSOR DECODED BLACK",pal_cursor_decoded_counts[0]);
        pal_boottrace_hex("CURSOR DECODED WHITE",pal_cursor_decoded_counts[1]);
        pal_boottrace_hex("CURSOR DECODED TRANSPARENT",pal_cursor_decoded_counts[2]);
        pal_boottrace_hex("CURSOR DECODED INVERT",pal_cursor_decoded_counts[3]);
        pal_boottrace_hex("CURSOR MASK MISMATCHES",pal_cursor_mask_mismatches);
    }
    pal_boottrace_hex("CURSOR WANTS SHAPE",pal_win16_cursor.wants_shape);
    pal_boottrace_hex("CURSOR VISIBLE",pal_win16_cursor.image.visible);
    pal_boottrace_hex("CURSOR X",(unsigned)pal_win16_cursor.x);
    pal_boottrace_hex("CURSOR Y",(unsigned)pal_win16_cursor.y);
    if (force) {
        pal_cursor_history_trace();
        pal_boottrace_hex("CURSOR HIDES SHAPE",pal_win16_cursor.hide_shape);
        pal_boottrace_hex("CURSOR HIDES FULL",pal_win16_cursor.hide_full);
        pal_boottrace_hex("CURSOR HIDES OVERLAP",pal_win16_cursor.hide_overlap);
        pal_boottrace_hex("CURSOR HIDES MOVE",pal_win16_cursor.hide_move);
        pal_boottrace_hex("CURSOR SHOWS",pal_win16_cursor.shows);
        pal_boottrace_hex("CURSOR SHAPE REUSE",pal_win16_cursor.shape_reuse);
        pal_boottrace_hex("CURSOR TRANSPARENT SKIP",pal_win16_cursor.transparent_skip);
        pal_boottrace_hex("CURSOR SCAN BATCHES",pal_win16_cursor.scan_batches);
        pal_boottrace_hex("CURSOR SCAN DEFERRALS",pal_win16_cursor.scan_deferrals);
        pal_boottrace_hex("PERF OUTPUT SCANLINE",pal_perf_scan);
        pal_boottrace_hex("PERF OUTPUT RECT",pal_perf_rect);
        pal_boottrace_hex("PERF OUTPUT POLYLINE",pal_perf_poly);
        pal_boottrace_hex("PERF OUTPUT HINT",pal_perf_hint);
        pal_boottrace_hex("PERF OUTPUT OTHER",pal_perf_other_output);
        pal_boottrace_hex("PERF BITBLT",pal_perf_blt);
        pal_boottrace_hex("PERF TEXT",pal_perf_text);
        pal_boottrace_hex("PERF PIXEL",pal_perf_pixel);
        {
            unsigned op,kind;
            for (op=0;op<PAL_POINT_OPS;++op) {
                pal_boottrace_hex("POINT OP",op);
                for (kind=0;kind<PAL_POINT_KINDS;++kind) {
                    pal_boottrace_hex("POINT TARGET",kind);
                    pal_boottrace_hex("POINT CALLS",pal_point_calls[op][kind]);
                    pal_boottrace_hex("POINT FAILURES",pal_point_failures[op][kind]);
                }
            }
        }
        pal_boottrace_hex("PERF FASTBORDER",pal_perf_border);
        pal_boottrace_hex("PERF DIB",pal_perf_dib);
    }
}
#define PAL_CURSOR_COUNT(x) pal_cursor_count(&(x))
#else
#define PAL_CURSOR_COUNT(x) ((void)0)
#define pal_cursor_trace_snapshot(force) ((void)0)
#endif

static void pal_cursor_draw_begin(void)
{
    if (pal_active_host && pal_win16_cursor.screen ==
            &pal_active_host->device)
        pal_cursor16_begin_draw(&pal_win16_cursor);
}
/* Clip in long coordinates before converting to Win16 int dimensions.
 * Only screen operands can overlap the saved-under cursor. */
static void pal_cursor_draw_hold(void)
{
    if (pal_active_host && pal_win16_cursor.screen==&pal_active_host->device)
        pal_cursor16_hold(&pal_win16_cursor);
}
static void pal_cursor_exclude_bounds(RG_Device *target, long l, long t,
    long r, long b, const RG_Rect *clip)
{
    if (!target || target!=pal_win16_cursor.screen) return;
    if (clip) {
        if (l<clip->left) l=clip->left;
        if (t<clip->top) t=clip->top;
        if (r>clip->right) r=clip->right;
        if (b>clip->bottom) b=clip->bottom;
    }
    if (l<0) l=0;
    if (t<0) t=0;
    if (r>(long)target->surface.width) r=target->surface.width;
    if (b>(long)target->surface.height) b=target->surface.height;
    if (l<r && t<b && r<=32767L && b<=32767L)
        pal_cursor16_exclude_rect(&pal_win16_cursor,(int)l,(int)t,
                                  (int)(r-l),(int)(b-t));
}
static void pal_cursor_draw_end(void)
{
    if (pal_win16_cursor.draw_depth)
        pal_cursor16_end_draw(&pal_win16_cursor);
    pal_cursor_trace_snapshot(0);
#if defined(PAL_WIN31_ENH_HOOK) && defined(PAL_WIN31_BOOTTRACE)
    pal_hook_trace_live();
#endif
}


/* GDI-owned PDEVICE handoff, used by the dormant transactional startup.
 * GDI allocates a far PDEVICE according to GDIINFO.dpDEVICEsize. The
 * framebuffer session remains in persistent driver storage; only the
 * 20-byte wire PDEVICE is copied into GDI's buffer. Never cast the GDI
 * FAR address to a near PAL_PDEVICE pointer, and never bind an unverified
 * host or a token not identical to the destination address.
 *
 * The transactional Win16 startup uses this ONLY after BIOS, framebuffer
 * and palette startup complete. No video-mode change happens here. */
int FAR PASCAL pal_win16_publish_host(PAL_ScreenHost *host,
                                      LPVOID gdi_pdevice)
{
    PAL_PDEVICE image;
    PAL_U32 token;
    const unsigned char *source;
    unsigned char FAR *target;
    unsigned i;
    if (pal_active_host || !gdi_pdevice ||
        (PAL_U32)(PAL_U16)FP_OFF(gdi_pdevice) +
        (PAL_U32)sizeof(image) > 65536UL) return 0;
    token=pal_ddi_far_token((PAL_U16)FP_SEG(gdi_pdevice),
                            (PAL_U16)FP_OFF(gdi_pdevice));
    if (!pal_screen_host_gdi_snapshot(host,token,&image)) {
        pal_boottrace("PUBLISH SNAPSHOT FAIL");
        return 0;
    }
    source=(const unsigned char *)&image;
    target=(unsigned char FAR *)gdi_pdevice;
    for (i=0; i<sizeof(image); ++i) target[i]=source[i];
#if defined(PAL_WIN31_BOOTTRACE)
    pal_cursor_history_used=pal_cursor_history_overflow=0;
    for (i=0;i<PAL_OP_KINDS;++i) pal_op_used[i]=pal_op_dropped[i]=0;
    pal_mask_serial=pal_mask_dropped=0;
    pal_control_serial=pal_control_dropped=0;
    pal_save_serial=pal_save_dropped=0;
    pal_save_palette_calls=pal_save_color_calls=0;
#endif
    pal_cursor16_bind(&pal_win16_cursor,&host->device);
#ifdef PAL_WIN31_S3
    pal_s3_vdd_bind_cursor(&pal_win16_cursor);
#endif
    pal_active_host=host;
    pal_boottrace_hex("PDEVICE TYPE", (unsigned)target[0] | ((unsigned)target[1]<<8));
    pal_boottrace_hex("PDEVICE SIZE", sizeof(image));
    pal_boottrace("PUBLISH OK");
    return 1;
}

/* Complete hardware setup -> validated PDEVICE copy -> DDI binding as
 * one transaction. Publication is the sole exposure of the live host.
 * The portable coordinator rolls back hardware if this copy fails.
 * This path is gated OFF in PALSTAGE. PALTRIAL may opt in under Standard
 * mode alone; Windows real-world GDI, font and IRQ behavior is unproven. */
static unsigned pal_advertised_bios;
#ifndef PAL_WIN31_S3
typedef struct PAL_Win16Commit {
    LPVOID gdi_far_destination;
} PAL_Win16Commit;

static int pal_win16_publish_transaction(void *context,
                                         const PAL_PDEVICE *image)
{
    PAL_Win16Commit *commit=(PAL_Win16Commit *)context;
    (void)image; /* publisher re-checks host and token before FAR writes */
    return commit && pal_win16_publish_host(&pal_native_session.host,
                                             commit->gdi_far_destination);
}

/* Activation helpers keep native state and ownership local to the adapter. */
static int pal_native_port(ET4K_Port *p,const PAL_ET4KPlan *plan)
{
    if (!pal_win16_et4k_port(&pal_native_adapter,p)) return 0;
    pal_native_adapter.allow_800=plan->bios_mode==ET4K_BIOS_800X600X8;
    return 1;
}
static int pal_native_start(ET4K_Port *port,
    const PAL_ET4KPlan *plan, PAL_U32 token, PAL_Win16Commit *commit)
{
#ifdef PAL_WIN31_UNIFIED
    if (plan->mode.format==RG_FMT_INDEX4) {
        PAL_VgaPlanarPort planar_io;
        PAL_ScreenHost *host=&pal_native_session.host;
        if (!PAL_ENH_ACTIVE || PAL_ENH_RUNTIME!=2u ||
            plan->status!=PAL_ET4K_PLAN_OK ||
            plan->bios_mode!=0x12u || plan->configured_bytes!=524288UL ||
            plan->mode.width!=640u || plan->mode.height!=480u ||
            plan->framebuffer_bytes!=153600UL || host->running) return 0;
        pal_win16_planar_port(port,&planar_io);
        pal_vga_planar_setup(&pal_native_planar,planar_io,plan->configured_bytes);
        pal_vga_planar_make_hardware(&pal_native_planar,&pal_native_session.hardware);
        if (!pal_screen_host_start_mode(host,&pal_native_session.hardware,
                                       640u,480u,RG_FMT_INDEX4,token,0,0)) {
            pal_boottrace_hex("PLANAR STARTUP STAGE",pal_native_planar.startup_stage);
            return 0;
        }
        pal_boottrace_hex("PLANAR STARTUP STAGE",pal_native_planar.startup_stage);
        if (!pal_win16_publish_host(host,commit->gdi_far_destination)) {
            pal_screen_host_stop(host);
            return 0;
        }
        return 1;
    }
#endif
    return pal_et4k_session_start_published(&pal_native_session,*port,plan,
        token,pal_win16_publish_transaction,commit,
        PAL_ENH_ACTIVE ? (plan->bios_mode==ET4K_BIOS_800X600X8 ?
            PAL_ET4K_AUTH_ENH_800 : PAL_ET4K_AUTH_ENH_STARTUP) :
            PAL_ET4K_AUTH_STANDARD);
}
#endif /* ET4000 activation helpers */
#ifdef PAL_WIN31_TRIAL_MODE
#ifdef PAL_WIN31_BOOTTRACE
static void pal_gate_trace(unsigned long flags,unsigned vram,unsigned key)
{
    char msg[]="GATE FLAGS=00000000 VRAM=0000 KEY=0000";
    static const char hex[]="0123456789ABCDEF";
    unsigned i;
    for (i=0;i<8u;++i)
        msg[18u-i]=hex[(unsigned)(flags >> (4u*i)) & 15u];
    for (i=0;i<4u;++i) {
        msg[28u-i]=hex[(vram >> (4u*i)) & 15u];
        msg[37u-i]=hex[(key >> (4u*i)) & 15u];
    }
    pal_boottrace(msg);
}
#endif
#endif

/* Shared task-context profile controls; no file I/O in mouse/timer DDIs.
 * The S3 default draw-color trace remains off, ET4000 retains its
 * historical default, and neither route changes hardware policy here. */
#if defined(PAL_WIN31_S3) || defined(PAL_WIN31_UNIFIED)
static void pal_win16_runtime_options(int enhanced,int draw_default)
{
    pal_win16_cursor.mailbox386=enhanced &&
        GetPrivateProfileInt("Palettium","CursorMailbox386",1,"SYSTEM.INI") != 0;
    pal_boottrace(pal_win16_cursor.mailbox386 ? "CURSOR MAILBOX 386" :
                                               "CURSOR MAILBOX LEGACY");
    pal_cursor_timer=GetPrivateProfileInt("Palettium","CursorTimer",1,
                                          "SYSTEM.INI") != 0;
    pal_boottrace(pal_cursor_timer ? "CURSOR TIMER ON" : "CURSOR TIMER OFF");
    pal_cursor_scan_batch=GetPrivateProfileInt("Palettium","CursorScanBatch",1,
                                               "SYSTEM.INI") != 0;
    pal_boottrace(pal_cursor_scan_batch ? "CURSOR SCAN BATCH ON" :
                                        "CURSOR SCAN BATCH OFF");
#ifdef PAL_WIN31_BOOTTRACE
    pal_render_trace=GetPrivateProfileInt("Palettium","RenderTrace",0,
                                         "SYSTEM.INI") != 0;
    pal_hang_trace=GetPrivateProfileInt("Palettium","HangTrace",0,
                                       "SYSTEM.INI") != 0;
    pal_boottrace(pal_render_trace ? "RENDER TRACE ON" : "RENDER TRACE OFF");
    pal_pixel_trace=GetPrivateProfileInt("Palettium","PixelTrace",0,
                                        "SYSTEM.INI") != 0;
    pal_boottrace(pal_pixel_trace ? "PIXEL TRACE ON" : "PIXEL TRACE OFF");
    pal_op_trace=GetPrivateProfileInt("Palettium","OpTrace",0,
                                     "SYSTEM.INI") != 0;
    pal_boottrace(pal_op_trace ? "OP TRACE ON" : "OP TRACE OFF");
    if (pal_hang_trace) pal_boottrace("HANG TRACE ON");
    pal_mask_trace=GetPrivateProfileInt("Palettium","MaskTrace",0,
                                      "SYSTEM.INI") != 0;
    pal_boottrace(pal_mask_trace ? "MASK TRACE ON" : "MASK TRACE OFF");
    pal_control_trace=GetPrivateProfileInt("Palettium","ControlTrace",0,
                                         "SYSTEM.INI") != 0;
    pal_boottrace(pal_control_trace ? "CONTROL TRACE ON" : "CONTROL TRACE OFF");
    pal_save_trace=GetPrivateProfileInt("Palettium","SaveTrace",0,
                                       "SYSTEM.INI") != 0;
    pal_boottrace(pal_save_trace ? "SAVE TRACE ON" : "SAVE TRACE OFF");
    pal_draw_trace=GetPrivateProfileInt("Palettium","DrawColorTrace",draw_default,
                                       "SYSTEM.INI") != 0;
    pal_boottrace(pal_draw_trace ? "DRAW COLOR TRACE ON" : "DRAW COLOR TRACE OFF");
#else
    (void)draw_default;
#endif
}
#endif

#ifdef PAL_WIN31_S3
static PAL_S3Route pal_s3_read_profile(PAL_S3Profile *p)
{
    unsigned n,m;
    p->flags=(unsigned long)GetWinFlags();
    p->kib=(unsigned)GetPrivateProfileInt("Palettium","VRAMKiB",0,"SYSTEM.INI");
    p->key=(unsigned)GetPrivateProfileInt("Palettium","S3TrialEnable",0,"SYSTEM.INI");
    p->accel=(unsigned)GetPrivateProfileInt("Palettium","S3Accel",0,"SYSTEM.INI");
    p->enh_key=0;
    p->vdd[0]=p->grabber[0]=0;
    if ((p->flags&0x0031UL)==0x0021UL) {
        p->enh_key=(unsigned)GetPrivateProfileInt("Palettium","S3EnhancedStartup",0,"SYSTEM.INI");
        n=(unsigned)GetPrivateProfileString("386Enh","display","",p->vdd,sizeof(p->vdd),"SYSTEM.INI");
        m=(unsigned)GetPrivateProfileString("boot","386grabber","",p->grabber,sizeof(p->grabber),"SYSTEM.INI");
        if (n>=sizeof(p->vdd)-1u || m>=sizeof(p->grabber)-1u)
            p->vdd[0]=p->grabber[0]=0;
        p->vdd[sizeof(p->vdd)-1u]=p->grabber[sizeof(p->grabber)-1u]=0;
    }
    return pal_s3_profile_route(p);
}
static int pal_win16_activate(LPVOID destination)
{
    S3TrioPort port;
    PAL_S3Profile profile;
    PAL_S3Route route=pal_s3_read_profile(&profile);
    const PAL_S3VddOps *vdd=0;
    PAL_ScreenHost *host=&pal_native_session.host;
    if (pal_active_host || !PAL_FAR_FITS(destination,sizeof(PAL_PDEVICE)) ||
        pal_advertised_bios!=S3TRIO_BIOS_640X480X8 ||
        route==PAL_S3_BLOCKED) return 0;
    if (route==PAL_S3_ENH_STARTUP) {
        vdd=pal_s3_vdd_native_ops();
        if (!vdd) return 0;
        pal_boottrace("S3 ENH OEM VDD STARTUP");
    }
    if (!pal_win16_s3_port(&pal_native_adapter,&port)) return 0;
    if (!pal_s3_session_start(&pal_native_session,port,&profile,vdd,
                             pal_operand_token(destination))) return 0;
    if (!pal_win16_publish_host(host,destination)) {
        pal_s3_session_stop(&pal_native_session);
        return 0;
    }
    return 1;
}
#else
static int pal_win16_activate(LPVOID destination)
{
    PAL_ET4KPlan plan;
    ET4K_Port port;
    PAL_Win16Commit commit;
    PAL_U32 token;
#ifdef PAL_WIN31_ENH_HOOK
    unsigned original_selector=0;
#endif
    if (!destination || pal_active_host ||
        !pal_win16_et4k_profile_plan(&plan)) {
        pal_boottrace("ACT PLAN FAIL");
        return 0;
    }
    pal_boottrace("ACT PLAN OK");
    /* Platform-adapter lookup is deliberately after the pure planning
     * preflight; no A000 selector or I/O is touched during style=1. */
    if ((PAL_ENH_ACTIVE ?
         (plan.vdd_assessment != PAL_VDD_UNVERIFIED ||
          plan.configured_bytes != 524288UL ||
          (plan.bios_mode==ET4K_BIOS_800X600X8 ?
            (plan.mode.width!=800u || plan.mode.height!=600u ||
             PAL_ENH_RUNTIME!=2u) : plan.mode.height!=480u)) :
         (plan.vdd_assessment != PAL_VDD_NOT_ENHANCED)) ||
        (PAL_U32)(PAL_U16)FP_OFF(destination) +
        (PAL_U32)sizeof(PAL_PDEVICE) > 65536UL) {
        pal_boottrace("ACT PRECHECK FAIL");
        return 0;
    }
    if (plan.bios_mode!=pal_advertised_bios &&
        (plan.bios_mode==ET4K_BIOS_800X600X8 || pal_advertised_bios==ET4K_BIOS_800X600X8 ||
         plan.bios_mode==0x12u || pal_advertised_bios==0x12u)) {
        pal_boottrace("ACT ADVERTISED MODE MISMATCH");
        return 0;
    }
#ifdef PAL_WIN31_ENH_STARTUP
    if (PAL_ENH_ACTIVE) {
        unsigned selector;
        pal_boottrace("ENH API QUERY ENTER");
        selector=pal_win16_vdd_selector();
        pal_boottrace_hex("ENH API SELECTOR",selector);
        if (!selector) return 0;
#ifdef PAL_WIN31_ENH_HOOK
        original_selector=selector;
#endif
        pal_boottrace("ENH STARTUP ONLY NO ASSISTED SAVE");
    }
#endif
    if (!pal_native_port(&port,&plan)) {
        pal_boottrace("ACT PORT FAIL");
        return 0;
    }
    pal_boottrace("ACT PORT OK");
    token=pal_operand_token(destination);
    /* context points to a typed stack object that HOLDS the FAR pointer.
     * Never cast GDI's FAR LPVOID directly to the callback's untyped void*. */
    commit.gdi_far_destination=destination;
    {
        int succeeded=pal_native_start(&port,&plan,token,&commit);
        if (succeeded && (plan.bios_mode==ET4K_BIOS_800X600X8 || plan.bios_mode==0x12u)) {
            pal_boottrace_hex("PDEVICE BPP",pal_native_session.host.pdevice.bpp);
            pal_boottrace_hex("PDEVICE WIDTH",pal_native_session.host.pdevice.width);
            pal_boottrace_hex("PDEVICE HEIGHT",pal_native_session.host.pdevice.height);
            pal_boottrace_hex("PDEVICE PITCH",pal_native_session.host.pdevice.pitch);
        }
#ifdef PAL_WIN31_ENH_HOOK
        if (succeeded && PAL_ENH_ACTIVE && PAL_ENH_RUNTIME!=0u) {
            unsigned status,selector,count;
            /* Install only AFTER a complete successful publication. No
             * hook can escape a failed hardware startup transaction. */
#ifdef PAL_WIN31_NATIVE_REPAINT
            if (PAL_ENH_RUNTIME==2u) pal_native_repaint_resolve();
#endif
            pal_boottrace("HOOK INSTALL ENTER");
            status=pal_hook_install();
            pal_boottrace_hex("HOOK INSTALL STATUS",status);
            if (status==1u) {
                /* A real, read-only chained request; never synthesize a
                 * switch notification or invoke the returned VDD API. */
                selector=pal_win16_vdd_selector();
                pal_boottrace_hex("HOOK CHAIN SELECTOR",selector);
                count=pal_hook_read(PAL_HOOK_QUERY);
                pal_boottrace_hex("HOOK CHAIN QUERY COUNT",count);
                pal_boottrace(selector==original_selector && count ?
                    "HOOK CHAIN PROBE OK" : "HOOK CHAIN PROBE FAIL");
#if defined(PAL_WIN31_BOOTTRACE)
                pal_hook_recovered_fg=0;
                pal_hook_recovery_enabled=(selector==original_selector && count);
#ifdef PAL_WIN31_NATIVE_REPAINT
                if (pal_hook_recovery_enabled && pal_user_repaint)
                    pal_repaint_arm(&pal_repaint,pal_hook_read(PAL_HOOK_FG));
#endif
                pal_hook_live_enabled=1;
                pal_hook_live_seen=0;
                pal_hook_live_calls=0;
                pal_hook_trace_live();
#endif
            }
            /* Failures are logged, not converted into GDI load failure:
             * an uncertain vector may already reference resident code. */
        }
#endif
        pal_boottrace(succeeded ? "ACT SESSION OK" : "ACT SESSION FAIL");
        return succeeded;
    }
}


#endif /* native activation target */

/* DDK Win3.x cursor DDI. Inquire is called before Enable, so it does
 * not require a screen host. The shape wire header is 6 signed WORDs,
 * followed by height*4 AND bytes and height*4 XOR bytes. Preflight
 * segment bounds and copy to near storage before touching old cursor. */
WORD FAR PASCAL Inquire(LPVOID information)
{
    WORD FAR *out=(WORD FAR *)information;
    pal_boottrace("INQUIRE ENTER");
    if (!information || (PAL_U32)(PAL_U16)FP_OFF(information)+4UL>65536UL)
        return 0;
    out[0]=1u; /* IBM PC Microsoft Mouse X mickeys-per-pixel */
    out[1]=2u; /* Y */
    pal_boottrace("INQUIRE OK");
    return 4u;
}
void FAR PASCAL SetCursor(LPVOID shape)
{
    unsigned char header[PAL_CURSOR16_HEADER];
    unsigned char raw[PAL_CURSOR16_MAX_WIRE];
    const unsigned char FAR *far_bytes=(const unsigned char FAR *)shape;
    unsigned available,need,i;
    PAL_U32 remaining;
#ifdef PAL_WIN31_S3
    pal_s3_vdd_sync();
#endif
#ifdef PAL_WIN31_ENH_HOOK
    pal_hook_sync();
#endif
    PAL_CURSOR_COUNT(pal_cursor_sets);
    if (!shape) {
        PAL_CURSOR_COUNT(pal_cursor_nulls);
        (void)pal_cursor16_set(&pal_win16_cursor,0,0);
        return;
    }
    remaining=65536UL-(PAL_U32)(PAL_U16)FP_OFF(shape);
    if (remaining<(PAL_U32)PAL_CURSOR16_HEADER) {
        PAL_CURSOR_COUNT(pal_cursor_rejects);
        return;
    }
    available=(unsigned)(remaining>(PAL_U32)PAL_CURSOR16_MAX_WIRE ?
                (PAL_U32)PAL_CURSOR16_MAX_WIRE : remaining);
    for (i=0;i<PAL_CURSOR16_HEADER;++i) header[i]=far_bytes[i];
#if defined(PAL_WIN31_BOOTTRACE)
    for (i=0;i<6u;++i)
        pal_cursor_header[i]=(unsigned)header[i*2u] |
                             ((unsigned)header[i*2u+1u]<<8);
    pal_cursor_header_seen=1;
#endif
    need=pal_cursor16_wire_size(header,available);
    if (!need) {
        PAL_CURSOR_COUNT(pal_cursor_rejects);
        return;
    }
    for (i=0;i<need;++i) raw[i]=far_bytes[i];
    if (pal_cursor16_set(&pal_win16_cursor,raw,need)) {
#if defined(PAL_WIN31_BOOTTRACE)
        pal_cursor_measure_masks(raw,&pal_win16_cursor.image);
#endif
        PAL_CURSOR_COUNT(pal_cursor_accepts);
        /* Shape changes need not wait for another GDI drawing call.
         * Existing compositor guard still defers if drawing is active. */
        pal_cursor16_check(&pal_win16_cursor);
#if defined(PAL_WIN31_BOOTTRACE)
        pal_cursor_history_record(raw,need);
#endif
    } else {
        PAL_CURSOR_COUNT(pal_cursor_rejects);
    }
}
/* No device access at mouse-interrupt time. CheckCursor is called at
 * timer interrupt time; on a released drawing transaction it may apply
 * queued movement. This is a staging implementation: native nested-mouse
 * critical-region handling remains unverified, so Enable stays gated. */
void FAR PASCAL MoveCursor(WORD x,WORD y)
{
    PAL_CURSOR_COUNT(pal_cursor_moves);
    pal_cursor16_post_move(&pal_win16_cursor,(short)x,(short)y);
}
void FAR PASCAL CheckCursor(void)
{
#ifdef PAL_WIN31_S3
    /* The native VDD callback can interrupt the normal cursor timer. */
    if (!pal_s3_vdd_cursor_ready()) return;
#endif
    if (!pal_cursor_timer) {
        PAL_CURSOR_COUNT(pal_cursor_checks);
        return;
    }
#ifdef PAL_WIN31_ENH_HOOK
    pal_hook_sync();
#endif
    PAL_CURSOR_COUNT(pal_cursor_checks);
    pal_cursor16_check(&pal_win16_cursor);
}

/* KERNEL/USER resolve DISPLAY ordinal 500 and pass a byte flag in a
 * WORD stack slot. Only the experimental PALXRPT uses the documented
 * re-enable callback to retry a pending foreground repaint. No tracing
 * or file I/O here; other builds remain stubs. */
void FAR PASCAL UserRepaintDisable(WORD disable)
{
#ifdef PAL_WIN31_NATIVE_REPAINT
    if (PAL_ENH_ACTIVE && PAL_ENH_RUNTIME==2u) {
        pal_repaint_permission(&pal_repaint,disable);
        if (!pal_repaint.blocked) pal_native_repaint_try();
    }
#else
    (void)disable;
#endif
}

/* Default PALSTAGE always refuses. PALTRIAL remains Standard only;
 * PALX386 is a separate startup-only Enhanced experiment for a particular
 * reference configuration and explicit operator key. Neither is production. */
static int pal_win16_install_ready(void)
{
#ifdef PAL_WIN31_S3
    PAL_S3Profile profile;
    PAL_S3Route route=pal_s3_read_profile(&profile);
    int allowed=!pal_active_host && route!=PAL_S3_BLOCKED;
#ifdef PAL_WIN31_BOOTTRACE
    pal_gate_trace(profile.flags,profile.kib,profile.key);
    pal_boottrace_hex("S3 ACCEL REQUEST",profile.accel);
#endif
    if (allowed) pal_win16_runtime_options(route==PAL_S3_ENH_STARTUP,0);
    pal_boottrace(!allowed ? "S3 GATE BLOCKED" :
        route==PAL_S3_STANDARD ? "S3 STANDARD GATE OK" : "S3 ENH PROFILE GATE OK");
    return allowed;
#elif defined(PAL_WIN31_TRIAL_MODE)
    unsigned long flags=(unsigned long)GetWinFlags();
    unsigned vram=(unsigned)GetPrivateProfileInt("Palettium","VRAMKiB",0,
                                                "SYSTEM.INI");
    unsigned key=(unsigned)GetPrivateProfileInt("Palettium","TrialEnable",0,
                                               "SYSTEM.INI");
    int allowed;
#ifdef PAL_WIN31_ENH_STARTUP
    char vdd[32],grabber[32];
    unsigned n,m;
#ifdef PAL_WIN31_UNIFIED
    /* Never change the route of an already published session. */
    if (pal_active_host) return 0;
    pal_unified_enhanced=(flags & 0x0031UL)==0x0021UL;
    pal_win16_runtime_options(PAL_ENH_ACTIVE,1);
    pal_boottrace(PAL_ENH_ACTIVE ? "UNIFIED ENHANCED ROUTE" :
                                  "UNIFIED STANDARD ROUTE");
    if (PAL_ENH_ACTIVE) {
        pal_enh_runtime=(unsigned)GetPrivateProfileInt("Palettium",
                                "EnhancedRuntime",2,"SYSTEM.INI");
        pal_boottrace_hex("ENH RUNTIME MODE",pal_enh_runtime);
        if (pal_enh_runtime>2u) {
            pal_boottrace("ENH RUNTIME INVALID");
            return 0;
        }
        if (pal_enh_runtime==0u) pal_boottrace("ENH STARTUP ONLY NO HOOK");
        else if (pal_enh_runtime==1u) pal_boottrace("ENH PASSIVE HOOK ONLY");
#endif
    vdd[0]=0; grabber[0]=0;
    key=(unsigned)GetPrivateProfileInt("Palettium","EnhancedStartup",0,"SYSTEM.INI");
    n=(unsigned)GetPrivateProfileString("386Enh","display","",vdd,sizeof(vdd),"SYSTEM.INI");
    m=(unsigned)GetPrivateProfileString("boot","386grabber","",grabber,sizeof(grabber),"SYSTEM.INI");
    vdd[sizeof(vdd)-1u]=0; grabber[sizeof(grabber)-1u]=0;
    allowed=n<sizeof(vdd)-1u && m<sizeof(grabber)-1u &&
        pal_win31_enh_startup_permitted(flags,vram,key,vdd,grabber);
    pal_boottrace("ENH EXPERIMENT GATE");
#ifdef PAL_WIN31_ENH_HOOK
    if ((unsigned)GetPrivateProfileInt("Palettium","EnhancedHook",0,
                                      "SYSTEM.INI") != PAL_HOOK_KEY)
        allowed=0;
    pal_boottrace("ENH PASSIVE HOOK GATE");
#ifdef PAL_WIN31_NATIVE_REPAINT
    if ((unsigned)GetPrivateProfileInt("Palettium","EnhancedRepaint",0,
                                      "SYSTEM.INI") != 4404u) allowed=0;
    pal_boottrace("ENH NATIVE REPAINT GATE");
#endif
#endif
#ifdef PAL_WIN31_UNIFIED
    } else {
        allowed=pal_win31_trial_permitted(flags,vram,key);
    }
#endif
#else
    allowed=pal_win31_trial_permitted(flags,vram,key);
#endif
#ifdef PAL_WIN31_BOOTTRACE
    pal_gate_trace(flags,vram,key);
#endif
    pal_boottrace(allowed ? "GATE OK" : "GATE BLOCKED");
    return allowed;
#else
    return 0;
#endif
}


/* GDI memory bitmap operands are segmented FAR BITMAP16 headers. Decode
 * them only after checking the first WORD and the 64 KiB header boundary.
 * The bits themselves are accessed with offset-preserving callbacks, never
 * by casting a Win16 far pointer to a flat/near RG_Surface.pixels. */
typedef PAL_BitmapAddress PAL_Win16Bits;

static rg_u8 pal_win16_bits_read(void *ctx, rg_offset offset)
{
    PAL_Win16Bits *bits = (PAL_Win16Bits *)ctx;
    const rg_u8 FAR *p=(const rg_u8 FAR *)MK_FP(
        (unsigned)(bits->address >> 16),
        (unsigned)((bits->address & 65535UL) + offset));
    return *p;
}

static void pal_win16_bits_write(void *ctx, rg_offset offset, rg_u8 value)
{
    PAL_Win16Bits *bits = (PAL_Win16Bits *)ctx;
    rg_u8 FAR *p=(rg_u8 FAR *)MK_FP((unsigned)(bits->address >> 16),
        (unsigned)((bits->address & 65535UL) + offset));
    *p=value;
}

/* Only huge operands take this path. Keep small bitmap accesses as before. */
static rg_u8 pal_win16_huge_read(void *ctx, rg_offset offset)
{
    PAL_U16 selector, within;
    if (!pal_ddi_bitmap_address((PAL_Win16Bits *)ctx,offset,&selector,&within))
        return 0;
    return *(const rg_u8 FAR *)MK_FP(selector,within);
}

static void pal_win16_huge_write(void *ctx, rg_offset offset, rg_u8 value)
{
    PAL_U16 selector, within;
    if (pal_ddi_bitmap_address((PAL_Win16Bits *)ctx,offset,&selector,&within))
        *(rg_u8 FAR *)MK_FP(selector,within)=value;
}

/* Map only one contiguous logical span, excluding selector padding. */
static void pal_win16_bits_block(void *ctx, rg_offset offset, rg_u8 *out,
                                  const rg_u8 *in, unsigned count)
{
    PAL_Win16Bits *bits=(PAL_Win16Bits *)ctx;
    PAL_U16 selector, within;
    unsigned n,i;
    rg_offset room;
    rg_u8 FAR *p;
    if (offset>=bits->capacity || count>bits->capacity-offset) return;
    while (count) {
        if (!pal_ddi_bitmap_address(bits,offset,&selector,&within)) return;
        room=bits->segment_bytes?bits->segment_bytes-within:65536UL-within;
        n=room<count?(unsigned)room:count;
        p=(rg_u8 FAR *)MK_FP(selector,within);
        if (out) { for (i=0;i<n;++i) out[i]=p[i]; out+=n; }
        else { for (i=0;i<n;++i) p[i]=in[i]; in+=n; }
        offset+=n; count-=n;
    }
}
static void pal_win16_bits_read_block(void *ctx, rg_offset off, rg_u8 *p, unsigned n)
{ pal_win16_bits_block(ctx,off,p,0,n); }
static void pal_win16_bits_write_block(void *ctx, rg_offset off, const rg_u8 *p, unsigned n)
{ pal_win16_bits_block(ctx,off,0,p,n); }

/* Selector access is shared with the planar storage provider. For
 * packed DDBs select the existing direct small/huge and block callbacks. */
static rg_u8 pal_win16_selector_read(void *ctx,PAL_U16 sel,PAL_U16 off)
{
    (void)ctx;
    return *(const rg_u8 FAR *)MK_FP(sel,off);
}
static void pal_win16_selector_write(void *ctx,PAL_U16 sel,PAL_U16 off,rg_u8 v)
{
    (void)ctx;
    *(rg_u8 FAR *)MK_FP(sel,off)=v;
}
static const PAL_DDIMemory pal_native_ddb_io={
    0,pal_win16_selector_read,pal_win16_selector_write
};
static const PAL_DDIPackedOps pal_native_packed_ops={
    {pal_win16_bits_read,pal_win16_bits_write},
    {pal_win16_huge_read,pal_win16_huge_write},
    pal_win16_bits_read_block,pal_win16_bits_write_block
};

#if defined(PAL_WIN31_BOOTTRACE)
static unsigned pal_bitmap_fail_budget=8u;
static unsigned pal_huge_bitmap_budget=4u;
static unsigned pal_mode_fail_budget=8u;
static unsigned pal_text_fail_budget=12u;
static DWORD pal_text_fail(unsigned reason)
{
    if (pal_text_fail_budget) {
        --pal_text_fail_budget;
        pal_boottrace_hex("TEXT FAIL REASON",reason);
    }
    return 0x80000000UL;
}
#else
#define pal_text_fail(reason) (0x80000000UL)
#endif

static int pal_win16_device(LPVOID operand, RG_Device *storage,
                             PAL_DDIBitmapStorage *binding, RG_Device **result)
{
    PAL_U32 token;
    PAL_BITMAP16 bitmap;
    const unsigned char FAR *from;
    unsigned char *to;
    RG_Device *bound;
#if defined(PAL_WIN31_BOOTTRACE)
    PAL_Win16Bits *bits=&binding->packed.map;
#endif
    unsigned i;
    if (!pal_active_host || !pal_active_host->running || !operand ||
        !pal_screen_host_output_ready(pal_active_host,
                     pal_active_host->ddi.screen_token)) return 0;
    token=pal_ddi_far_token((PAL_U16)FP_SEG(operand),
                            (PAL_U16)FP_OFF(operand));
    if (token == pal_active_host->ddi.screen_token) {
        bound=pal_ddi_bind_target(&pal_active_host->device,
            pal_active_host->ddi.screen_token,token,0,0,0,0,0);
        if (!bound) return 0;
        *result=bound;
        return 1;
    }
    if ((PAL_U32)(PAL_U16)FP_OFF(operand) +
        (PAL_U32)sizeof(bitmap)>65536UL ||
        *(const WORD FAR *)operand != 0u) return 0;
    from=(const unsigned char FAR *)operand;
    to=(unsigned char *)&bitmap;
    for (i=0; i<sizeof(bitmap); ++i) to[i]=from[i];
    bound=pal_ddi_bind_target(&pal_active_host->device,
        pal_active_host->ddi.screen_token,token,&bitmap,storage,binding,
        &pal_native_ddb_io,&pal_native_packed_ops);
    if (!bound) {
#if defined(PAL_WIN31_BOOTTRACE)
        if (pal_bitmap_fail_budget) {
            --pal_bitmap_fail_budget;
            pal_boottrace_hex("BITMAP REJECT REASON",
                pal_ddi_memory_bitmap_reason(&bitmap));
            pal_boottrace_hex("BITMAP REJECT WIDTH",(unsigned)bitmap.bmWidth);
            pal_boottrace_hex("BITMAP HEIGHT",(unsigned)bitmap.bmHeight);
            pal_boottrace_hex("BITMAP STRIDE",(unsigned)bitmap.bmWidthBytes);
            pal_boottrace_hex("BITMAP PLANES",(unsigned)bitmap.bmPlanes);
            pal_boottrace_hex("BITMAP BPP",(unsigned)bitmap.bmBitsPixel);
            pal_boottrace_hex("BITMAP BITS OFF",(unsigned)bitmap.bmBits);
            pal_boottrace_hex("BITMAP BITS SEL",(unsigned)(bitmap.bmBits>>16));
            pal_boottrace_hex("BITMAP PLANE BYTES LO",(unsigned)bitmap.bmWidthPlanes);
            pal_boottrace_hex("BITMAP PLANE BYTES HI",(unsigned)(bitmap.bmWidthPlanes>>16));
            pal_boottrace_hex("BITMAP SEG INDEX",(unsigned)bitmap.bmSegmentIndex);
            pal_boottrace_hex("BITMAP SCAN SEG",(unsigned)bitmap.bmScanSegment);
            pal_boottrace_hex("BITMAP FILL BYTES",(unsigned)bitmap.bmFillBytes);
        }
#endif
        return 0;
    }
#if defined(PAL_WIN31_BOOTTRACE)
    if (bound->surface.format==RG_FMT_INDEX4 &&
        binding->planar.increment && pal_huge_bitmap_budget) {
        --pal_huge_bitmap_budget;
        pal_boottrace_hex("PLANAR HUGE WIDTH",(unsigned)bitmap.bmWidth);
        pal_boottrace_hex("PLANAR HUGE HEIGHT",(unsigned)bitmap.bmHeight);
        pal_boottrace_hex("PLANAR HUGE PITCH",(unsigned)bitmap.bmWidthBytes);
        pal_boottrace_hex("PLANAR HUGE SEL STEP",binding->planar.increment);
        pal_boottrace_hex("PLANAR HUGE SCANS",binding->planar.scans);
        pal_boottrace_hex("PLANAR HUGE FILL",(unsigned)bitmap.bmFillBytes);
    } else if (bitmap.bmPlanes==1u && bits->segment_bytes && pal_huge_bitmap_budget) {
        --pal_huge_bitmap_budget;
        pal_boottrace_hex("HUGE BITMAP WIDTH",(unsigned)bitmap.bmWidth);
        pal_boottrace_hex("HUGE BITMAP HEIGHT",(unsigned)bitmap.bmHeight);
        pal_boottrace_hex("HUGE BITMAP BPP",bitmap.bmBitsPixel);
        pal_boottrace_hex("HUGE BITMAP STRIDE",(unsigned)bitmap.bmWidthBytes);
        pal_boottrace_hex("HUGE BITMAP SEL STEP",bits->increment);
        pal_boottrace_hex("HUGE BITMAP SCANS",(unsigned)bitmap.bmScanSegment);
        pal_boottrace_hex("HUGE BITMAP FILL",(unsigned)bitmap.bmFillBytes);
    }
#endif
    *result=bound;
    return 1;
}

#if defined(PAL_WIN31_BOOTTRACE)
/* Observe only ordinary validated small memory DDBs. Never sample screen
 * VRAM, selectors in huge bitmaps, or ignored BitBlt source operands.
 * No new file calls from mouse callbacks. Log one compact line per sample.
 * FAR range checks do not prove selector validity; same GDI-owned memory
 * contract as the actual raster operation. */
static int pal_mask_header(LPVOID operand, PAL_BITMAP16 *b)
{
    unsigned i;
    const unsigned char FAR *from;
    unsigned char *to;
    if (!pal_active_host || !pal_active_host->running ||
        !PAL_FAR_FITS(operand,sizeof(*b)) ||
        pal_operand_token(operand)
            ==pal_active_host->ddi.screen_token ||
        *(const WORD FAR *)operand!=0u) return 0;
    from=(const unsigned char FAR *)operand; to=(unsigned char *)b;
    for (i=0;i<sizeof(*b);++i) to[i]=from[i];
    return 1;
}
static int pal_mask_small(LPVOID operand, PAL_BITMAP16 *b)
{
    return pal_mask_header(operand,b) && b->bmWidth>0 && b->bmWidth<=64 &&
           b->bmHeight>0 && b->bmHeight<=64;
}
static void pal_mask_words(const char *label,const unsigned *v,unsigned count)
{
    static const char hex[]="0123456789ABCDEF";
    char msg[80];
    unsigned n=0,i,j;
    while (label[n] && n<78u) { msg[n]=label[n]; ++n; }
    for (i=0;i<count && n+5u<80u;++i) {
        msg[n++]=' ';
        for (j=0;j<4u;++j) msg[n++]=hex[(v[i]>>(12u-j*4u))&15u];
    }
    msg[n]=0;
    pal_boottrace(msg);
}
/* Screen=0100; memory=depth, OR 0200 for large canvases. FFFF is
 * unknown. Read only the initial BITMAP fields, not pixel data. */
static unsigned pal_draw_target(LPVOID dest)
{
    const PAL_BITMAP16 FAR *b;
    if (!pal_active_host || !dest) return 0xffffu;
    if (pal_ddi_far_token((PAL_U16)FP_SEG(dest),(PAL_U16)FP_OFF(dest))==
        pal_active_host->ddi.screen_token) return 0x100u;
    if (!PAL_FAR_FITS(dest,10UL)) return 0xffffu;
    b=(const PAL_BITMAP16 FAR *)dest;
    if (b->bmType || b->bmPlanes!=1u) return 0xffffu;
    return (unsigned)b->bmBitsPixel |
           (b->bmWidth>=128 && b->bmHeight>=128 ? 0x200u : 0u);
}
/* Hash deduplication avoids logging every scanline. Different records
 * can theoretically collide; this is diagnostic, not a proof of absence.
 * Per-kind caps prevent startup traffic exhausting every trace. */
static void pal_draw_record(unsigned kind,const char *label,
                            const unsigned *v,unsigned n)
{
    unsigned i;
    PAL_U32 h=2166136261UL;
    if (!pal_draw_trace || kind>=PAL_DRAW_TRACE_KINDS) return;
    for (i=0;i<n;++i) h=pal_diag_hash(h,(PAL_U32)v[i]&65535UL);
    for (i=0;i<pal_draw_count[kind];++i)
        if (pal_draw_seen[kind][i]==h) return;
    if (pal_draw_count[kind]>=PAL_DRAW_TRACE_MAX) {
        if (pal_draw_dropped[kind]!=0xffffu) ++pal_draw_dropped[kind];
        return;
    }
    pal_draw_seen[kind][pal_draw_count[kind]++]=h;
    pal_mask_words(label,v,n);
}
/* Preserve zero and one separately; coalesce larger lengths to bound
 * startup diversity. Negative geometry is distinguishable from zero. */
static unsigned pal_op_bucket(long n)
{
    if (n<0L) return 0xffffu;
    if (n<=1L) return (unsigned)n;
    if (n<=8L) return 8u;
    if (n<=32L) return 32u;
    if (n<=128L) return 128u;
    return 129u;
}
static void pal_op_record(unsigned kind,const unsigned *key)
{
    unsigned i,j;
    PAL_OpRecord *r;
    if (!pal_op_trace || kind>=PAL_OP_KINDS) return;
    for (i=0;i<pal_op_used[kind];++i) {
        r=&pal_op_records[kind][i];
        for (j=0;j<PAL_OP_FIELDS;++j)
            if (r->key[j]!=(PAL_U16)key[j]) break;
        if (j==PAL_OP_FIELDS) {
            if (r->calls!=65535u) ++r->calls;
            return;
        }
    }
    if (i==PAL_OP_MAX) {
        if (pal_op_dropped[kind]!=65535u) ++pal_op_dropped[kind];
        return;
    }
    r=&pal_op_records[kind][i];
    for (j=0;j<PAL_OP_FIELDS;++j) r->key[j]=(PAL_U16)key[j];
    r->calls=1u;
    ++pal_op_used[kind];
}
static void pal_op_dump(void)
{
    unsigned k,i,j,v[10];
    const PAL_OpRecord *r;
    for (k=0;k<PAL_OP_KINDS;++k) {
        for (i=0;i<pal_op_used[k];++i) {
            r=&pal_op_records[k][i];
            v[0]=k;
            for (j=0;j<PAL_OP_FIELDS;++j) v[j+1u]=r->key[j];
            v[9]=r->calls;
            pal_mask_words("OP COUNT",v,10u);
        }
        v[0]=k; v[1]=pal_op_used[k]; v[2]=pal_op_dropped[k];
        pal_mask_words("OP COVERAGE",v,3u);
    }
}
/* Only inspect operand headers after the real DDI validated them. No
 * dereference of ignored source, or of pointers on unsuccessful calls. */
static void pal_op_blt(LPVOID dest,LPVOID src,short w,short h,
                       unsigned code,LPVOID brush,BOOL result)
{
    unsigned v[PAL_OP_FIELDS];
    int uses_src=(code&0x33u)!=((code>>2)&0x33u);
    v[0]=result?pal_draw_target(dest):0xffffu;
    v[1]=uses_src?(result?pal_draw_target(src):0xffffu):0u;
    v[2]=code; v[3]=pal_op_bucket(w); v[4]=pal_op_bucket(h);
    v[5]=(brush!=0); v[6]=0u; v[7]=(unsigned)result;
    pal_op_record(0u,v);
}
static void pal_op_output(LPVOID dest,WORD style,WORD count,LPVOID points,
                          LPVOID pen,LPVOID brush,LPVOID mode,WORD result)
{
    unsigned v[PAL_OP_FIELDS],i;
    const PAL_POINT16 FAR *p=(const PAL_POINT16 FAR *)points;
    long lo=65536L,hi=0L,a,b,n;
    v[0]=result==1u?pal_draw_target(dest):0xffffu;
    v[1]=style; v[2]=0xffffu; v[3]=pal_op_bucket(count);
    v[4]=v[5]=0xffffu; v[6]=(pen!=0)|((brush!=0)?2u:0u);
    v[7]=result;
    /* Successful non-hint Output has already validated the array and
     * DRAWMODE. Geometry is nominal, before clipping and ROP evaluation. */
    if (result==1u && (style==4u || style==6u || style==18u)) {
        v[2]=*(const WORD FAR *)mode;
        if (style==6u) {
            v[4]=pal_op_bucket((long)p[1].x-p[0].x);
            v[5]=pal_op_bucket((long)p[1].y-p[0].y);
        } else {
            for (i=1u;i<count;++i) {
                if (style==4u) n=(long)p[i].y-p[i].x;
                else {
                    a=(long)p[i].x-p[i-1u].x;
                    b=(long)p[i].y-p[i-1u].y;
                    if (a<0L) a=-a;
                    if (b<0L) b=-b;
                    n=a>b?a:b;
                }
                if (n<lo) lo=n;
                if (n>hi) hi=n;
            }
            v[4]=pal_op_bucket(lo); v[5]=pal_op_bucket(hi);
        }
    }
    pal_op_record(1u,v);
}
/* Observe the glyph rectangle rather than the entire DDB. In particular,
 * USER may assemble an OEM resource into a much wider memory bitmap.
 * Only ordinary, validated memory is sampled; no screen reads, no huge
 * selectors, and no dereference of an ignored source or brush. */
static unsigned pal_control_operand(LPVOID p,PAL_BITMAP16 *b)
{
    if (!p || !pal_active_host || !pal_active_host->running) return 0u;
    if (pal_operand_token(p)==
        pal_active_host->ddi.screen_token) return 2u;
    if (pal_mask_header(p,b)) return 1u;
    return 3u;
}
static void pal_control_region(const char *label,unsigned serial,
                               unsigned kind,const PAL_BITMAP16 *b,
                               int x,int y,int w,int h)
{
    PAL_BitmapAddress a;
    unsigned v[12],i,j,pixel,min=255u,max=0u,n=0u;
    unsigned long offset;
    PAL_U32 hash=2166136261UL;
    const unsigned char FAR *raw;
    v[0]=serial; v[1]=kind;
    for (i=2u;i<12u;++i) v[i]=0xffffu;
    if (kind==1u) {
        v[2]=(unsigned)b->bmWidth; v[3]=(unsigned)b->bmHeight;
        v[4]=b->bmBitsPixel; v[5]=(unsigned)b->bmWidthBytes;
        v[6]=pal_ddi_memory_bitmap_reason(b);
        if (v[6]==0u && pal_ddi_bitmap_address_init(&a,b) &&
            !a.segment_bytes && x>=0 && y>=0 && w>0 && h>0 &&
            (long)x+w<=b->bmWidth && (long)y+h<=b->bmHeight) {
            raw=(const unsigned char FAR *)MK_FP((unsigned)(a.address>>16),
                                                  (unsigned)(a.address&65535UL));
            for (j=0u;j<(unsigned)h;++j) for (i=0u;i<(unsigned)w;++i) {
                offset=pal_diag_row((unsigned)y+j,(unsigned)b->bmWidthBytes);
                if (b->bmBitsPixel==1u) {
                    offset+=((unsigned)x+i)/8u;
                    pixel=(raw[(unsigned)offset]>>(7u-(((unsigned)x+i)&7u)))&1u;
                } else pixel=raw[(unsigned)(offset+(unsigned)x+i)];
                if (pixel) ++n;
                if (pixel<min) min=pixel;
                if (pixel>max) max=pixel;
                hash=pal_diag_hash(hash,(PAL_U32)pixel);
            }
            v[7]=n; v[8]=min; v[9]=max;
            v[10]=(unsigned)(hash>>16); v[11]=(unsigned)hash;
        }
    }
    pal_mask_words(label,v,12u);
}
static int pal_control_size(int w,int h)
{
    /* VGA checkbox cells are 14x13; allow other small control dimensions
     * and short horizontal atlas copies without logging general blits. */
    return w>=7 && w<=256 && h>=12 && h<=15;
}
static unsigned pal_mask_begin(void)
{
    if (pal_mask_serial==PAL_MASK_TRACE_MAX) {
        if (pal_mask_dropped!=0xffffu) ++pal_mask_dropped;
        return 0;
    }
    return ++pal_mask_serial;
}
static void pal_mask_sample(const char *label,unsigned serial,
                            const PAL_BITMAP16 *b)
{
    PAL_BitmapAddress bits;
    unsigned v[12],i,j,byte,ones=0,nonzero=0;
    PAL_U32 hash=2166136261UL;
    const unsigned char FAR *raw;
    v[0]=serial; v[1]=(unsigned)b->bmWidth; v[2]=(unsigned)b->bmHeight;
    v[3]=b->bmBitsPixel; v[4]=(unsigned)b->bmWidthBytes;
    v[5]=(unsigned)(b->bmBits>>16); v[6]=(unsigned)(b->bmBits&65535UL);
    v[7]=pal_ddi_memory_bitmap_reason(b);
    v[8]=v[9]=0xffffu; v[10]=v[11]=0;
    if (v[7]==0u && pal_ddi_bitmap_address_init(&bits,b) &&
        !bits.segment_bytes && bits.capacity<=4096UL) {
        raw=(const unsigned char FAR *)MK_FP(v[5],v[6]);
        for (i=0;i<(unsigned)bits.capacity;++i) {
            byte=raw[i];
            if (byte) ++nonzero;
            for (j=0;j<8u;++j) ones+=(byte>>j)&1u;
            hash=pal_diag_hash(hash,(PAL_U32)byte);
        }
        v[8]=nonzero; v[9]=ones;
        v[10]=(unsigned)(hash>>16); v[11]=(unsigned)hash;
    }
    pal_mask_words(label,v,12u);
}
/* Log object operands only on a selected monochrome draw. These are
 * the private indexed object colors before conversion. FFFF means absent
 * or invalid. Read DRAWMODE only when the caller supplies a fitting range. */
static int pal_win16_policy(PAL_ObjectPolicy *policy);
static void pal_mask_objects(unsigned serial,LPVOID pen,LPVOID brush,
                             LPVOID mode)
{
    RG_Pen p;
    RG_Brush b;
    const unsigned char FAR *src;
    unsigned char *dst;
    unsigned i,v[10],bit;
    PAL_ObjectPolicy policy;
    int valid=pal_win16_policy(&policy);
    v[0]=serial;
    for (i=1u;i<10u;++i) v[i]=0xffffu;
    if (PAL_FAR_FITS(pen,sizeof(p))) {
        src=(const unsigned char FAR *)pen; dst=(unsigned char *)&p;
        for (i=0;i<sizeof(p);++i) dst[i]=src[i];
        if (valid && rg_pen_valid_for_format(&p,policy.format)) {
            v[1]=p.color;
            if (policy.mono(policy.context,p.color,&bit)) v[2]=bit;
            v[3]=p.style;
        }
    }
    if (PAL_FAR_FITS(brush,sizeof(b))) {
        src=(const unsigned char FAR *)brush; dst=(unsigned char *)&b;
        for (i=0;i<sizeof(b);++i) dst[i]=src[i];
        if (valid && rg_brush_valid_for_format(&b,policy.format)) {
            v[4]=b.foreground;
            if (policy.mono(policy.context,b.foreground,&bit)) v[5]=bit;
            v[6]=b.style;
        }
    }
    if (PAL_FAR_FITS(mode,12UL)) {
        const WORD FAR *w=(const WORD FAR *)mode;
        v[7]=w[0]; v[8]=w[2]; v[9]=w[3];
    }
    pal_mask_words("MASK OBJECT",v,10u);
}
static void pal_mask_result(unsigned serial,unsigned result)
{
    unsigned v[2];
    v[0]=serial; v[1]=result;
    pal_mask_words("MASK RESULT",v,2u);
}
#endif

/* DIB conversion @19. Win3.x GDI supplies a 40-byte BITMAPINFOHEADER,
 * DWORD-aligned bottom-up scanlines and, on a palette device, WORD
 * logical palette indices after the header for color DDBs. For monochrome
 * destinations Win3.1 GDI emits WORD 0000/FFFF black/white masks.
 * A partial scan buffer starts
 * at its first supplied scan, not at the beginning of the whole DIB.
 * Non-palette devices use RGBQUAD tables in both directions, not WORDs.
 * Use the shared pixel API for DDB access. Unsupported formats return -1
 * (GDI simulation); malformed requests return 0. No GDI imports needed.
 * Uncompressed indexed 1/4/8bpp. DIB bytes are contiguous across
 * selectors, unlike the scanline-padded huge DDB layout. */
/* Windows 3.1 Standard and Enhanced are protected-mode environments:
 * huge global allocations use selectors eight apart. Unlike the DDB,
 * the DIB has no per-segment scan padding. Only accept a huge range
 * after KERNEL validates the complete caller-provided buffer. The
 * ordinary single-selector path retains its existing behavior. */
static int pal_dib_huge_ok(LPVOID data, PAL_U32 bytes, WORD get)
{
    PAL_U32 first,last,offset;
    if (!data || !bytes || !(GetWinFlags() & 1UL)) return 0;
    first=(PAL_U32)(PAL_U16)FP_SEG(data);
    offset=(PAL_U32)(PAL_U16)FP_OFF(data);
    if (bytes-1UL>0xffffffffUL-offset) return 0;
    last=offset+bytes-1UL;
    if (!first ||
        (last>>16)>(65535UL-first)/8UL) return 0;
    return get ? !IsBadHugeWritePtr(data,bytes) :
                 !IsBadHugeReadPtr(data,bytes);
}
static unsigned char FAR *pal_dib_byte(unsigned char FAR *base,
                                      PAL_U32 off, int is_huge)
{
    PAL_U32 linear;
    unsigned selector;
    if (!is_huge) return base+(unsigned)off;
    linear=(PAL_U32)(PAL_U16)FP_OFF(base)+off;
    selector=(unsigned)((PAL_U32)(PAL_U16)FP_SEG(base)+8UL*(linear>>16));
    return (unsigned char FAR *)MK_FP(selector,(PAL_U16)linear);
}
static unsigned pal_dib_word(const unsigned char FAR *p)
{
    return (unsigned)p[0] | ((unsigned)p[1]<<8);
}
static PAL_U32 pal_dib_dword(const unsigned char FAR *p)
{
    return (PAL_U32)pal_dib_word(p) | ((PAL_U32)pal_dib_word(p+2)<<16);
}
#if defined(PAL_WIN31_BOOTTRACE)
static unsigned pal_dib_trace_budget=128u;
static unsigned pal_fixed_dib_budget=12u;
#endif
/* A live session supplies its display-color policy at the DDI boundary. */
static int pal_win16_policy(PAL_ObjectPolicy *policy)
{
    if (!pal_active_host || !pal_active_host->running) return 0;
    switch (pal_active_host->device.surface.format) {
    case RG_FMT_INDEX4: return pal_ddi_policy_fixed16(policy,&pal_active_host->colors);
    case RG_FMT_INDEX8: return pal_ddi_policy_index8(policy,&pal_active_host->palette);
    default: return 0;
    }
}

/* Fixed-color DIBs carry actual RGBQUADs. Palette devices use
 * GDI's logical WORD table instead. Choose the wire contract once,
 * leaving the shared scan traversal and DDB binding independent. */
static rg_pixel pal_dib_rgb(const unsigned char FAR *q)
{
    return (rg_pixel)q[2] | ((rg_pixel)q[1]<<8) | ((rg_pixel)q[0]<<16);
}

static void pal_dib_quad(unsigned char FAR *q,rg_pixel rgb)
{
    q[0]=(unsigned char)(rgb>>16);
    q[1]=(unsigned char)(rgb>>8);
    q[2]=(unsigned char)rgb;
    q[3]=0;
}

static int pal_dib_fixed_get_table(const PAL_ObjectPolicy *policy,
    RG_PixelFormat fmt,unsigned bpp,unsigned used,
    unsigned char FAR *h,unsigned char *map)
{
    unsigned i,n,source_count;
    rg_pixel logical,physical;
    RG_PixelFormat table_format=fmt;
    source_count=1u<<rg_pixel_bits(fmt);
    if(bpp==1u) table_format=RG_FMT_INDEX1;
    n=1u<<rg_pixel_bits(table_format);
    if ((used && used<n) || !PAL_FAR_FITS(h,40UL+4UL*n)) return 0;
    for(i=0;i<source_count;++i) {
        if(!pal_ddi_color_info(policy,fmt,i,0,&logical,0)) return 0;
        if(table_format==fmt) map[i]=(unsigned char)i;
        else {
            if(!pal_ddi_color_info(policy,table_format,logical,1,
                                  &logical,&physical)) return 0;
            map[i]=(unsigned char)physical;
        }
    }
    for(i=0;i<n;++i) {
        if(!pal_ddi_color_info(policy,table_format,i,0,&logical,0)) return 0;
        pal_dib_quad(h+40u+4u*i,logical);
    }
    /* An 8bpp DIB can use just the 16 display colors (or two mono
     * colors). Set biClrUsed so the rest of the table is not needed. */
    h[32]=(unsigned char)n; h[33]=h[34]=h[35]=0;
    return 1;
}
static WORD pal_win16_dib_impl(LPVOID dest, WORD get, WORD start, WORD scans,
                               LPVOID data, LPVOID info, LPVOID translate,
                               int traced, unsigned save_op)
{
    unsigned char FAR *h=(unsigned char FAR *)info;
    unsigned char FAR *buffer=(unsigned char FAR *)data;
    const unsigned char FAR *table=(const unsigned char FAR *)translate;
    RG_Device mem,*d;
    PAL_ObjectPolicy policy;
    PAL_DDIBitmapStorage bits;
    PAL_U32 width,height,stride,bytes,used,off;
    unsigned bpp,colors,n,x,y,i,v,shift,mask,dbpp;
    unsigned char map[256];
    unsigned char FAR *cell;
    int is_huge,fixed;
    rg_pixel pixel,logical;
#if defined(PAL_WIN31_BOOTTRACE)
    unsigned seen_src[16],seen_out[16],sv[9];
    if (save_op) {
        for (i=0;i<16u;++i) seen_src[i]=seen_out[i]=0;
    }
#else
    (void)save_op;
#endif
    if (get>1u || !PAL_FAR_FITS(info,40UL)) return 0;
    if (pal_dib_dword(h)!=40UL || pal_dib_dword(h+16)!=0UL) return 0xffffu;
    width=pal_dib_dword(h+4); height=pal_dib_dword(h+8);
    bpp=pal_dib_word(h+14);
    if (pal_dib_word(h+12)!=1u || !width || !height ||
        width>32767UL || height>32767UL) return 0xffffu;
    if (bpp!=1u && bpp!=4u && bpp!=8u) return 0xffffu;
    stride=((width*bpp+31UL)/32UL)*4UL;
    if (!pal_win16_device(dest,&mem,&bits,&d) || d!=&mem) {
#if defined(PAL_WIN31_BOOTTRACE)
        if (traced) pal_boottrace("DIB UNSUPPORTED DEST");
#endif
        return 0xffffu;
    }
    if (d->surface.width!=width || d->surface.height!=height) {
#if defined(PAL_WIN31_BOOTTRACE)
        if (traced) {
            pal_boottrace_hex("DIB DEST WIDTH",d->surface.width);
            pal_boottrace_hex("DIB DEST HEIGHT",d->surface.height);
            pal_boottrace("DIB GEOMETRY MISMATCH");
        }
#endif
        return 0xffffu;
    }
    dbpp=rg_pixel_bits(d->surface.format);
    if (!pal_win16_policy(&policy) ||
        (d->surface.format!=RG_FMT_INDEX1 && d->surface.format!=policy.format))
        return 0xffffu;
#if defined(PAL_WIN31_BOOTTRACE)
    if (save_op) {
        PAL_U32 segment_bytes;
        sv[0]=save_op; sv[1]=dbpp; sv[2]=(unsigned)width;
        sv[3]=(unsigned)height; sv[4]=(unsigned)stride;
        if(d->surface.format==RG_FMT_INDEX4) {
            sv[5]=bits.planar.increment;
            segment_bytes=4UL*bits.planar.pitch*bits.planar.scans;
        } else {
            sv[5]=bits.packed.map.increment;
            segment_bytes=bits.packed.map.segment_bytes;
        }
        sv[6]=(unsigned)segment_bytes; sv[7]=(unsigned)(segment_bytes>>16);
        pal_mask_words("SAVE SOURCE",sv,8u);
    }
#endif
    fixed=policy.format!=RG_FMT_INDEX8;
    colors=1u<<bpp;
    used=pal_dib_dword(h+32);
#if defined(PAL_WIN31_BOOTTRACE)
    if (traced) {
        pal_boottrace_hex("DIB DEST BPP",dbpp);
        pal_boottrace_hex("DIB DEST WIDTH",d->surface.width);
        pal_boottrace_hex("DIB DEST HEIGHT",d->surface.height);
        pal_boottrace_hex("DIB COLORS USED LO",(unsigned)used);
        pal_boottrace_hex("DIB COLORS USED HI",(unsigned)(used>>16));
    }
#endif
    if (used>colors) return 0;
    n=used?(unsigned)used:colors;
    if (get && !data) {
        bytes=stride*height;
        for (i=0;i<4u;++i) h[20u+i]=(unsigned char)(bytes>>(8u*i));
        return 1u;
    }
    if (!scans || start>=height || (PAL_U32)scans>height-start) return 0;
    bytes=stride*(PAL_U32)scans;
#if defined(PAL_WIN31_BOOTTRACE)
    if (save_op) {
        sv[0]=save_op; sv[1]=(unsigned)bytes;
        sv[2]=(unsigned)(bytes>>16); sv[3]=(unsigned)FP_OFF(data);
        sv[4]=(unsigned)PAL_FAR_FITS(data,bytes);
        pal_mask_words("SAVE BUFFER",sv,5u);
    }
#endif
    is_huge=!PAL_FAR_FITS(data,bytes);
    if (is_huge && !pal_dib_huge_ok(data,bytes,get)) return 0xffffu;
    mask=colors-1u;
    if (!get) {
        if (!PAL_FAR_FITS(info,40UL+(fixed?4UL:2UL)*n)) return 0;
#if defined(PAL_WIN31_BOOTTRACE)
        if (traced) {
            pal_boottrace_hex("DIB TABLE ENTRY BYTES",fixed?4u:2u);
            pal_boottrace_hex("DIB TABLE FIRST",pal_dib_word(h+40u));
            if (n>1u) pal_boottrace_hex("DIB TABLE SECOND",
                                        pal_dib_word(h+(fixed?44u:42u)));
        }
#endif
        for (i=0;i<n;++i) {
            if (fixed) {
                if(!pal_ddi_color_info(&policy,d->surface.format,
                    pal_dib_rgb(h+40u+4u*i),1,&logical,&pixel)) return 0;
                map[i]=(unsigned char)pixel;
                continue;
            }
            v=pal_dib_word(h+40u+2u*i);
            if (!pal_ddi_dib_color(&policy,d->surface.format,(PAL_U16)v,&pixel)) {
#if defined(PAL_WIN31_BOOTTRACE)
                if (traced) {
                    pal_boottrace_hex("DIB BAD TABLE INDEX",i);
                    pal_boottrace_hex("DIB BAD TABLE VALUE",v);
                }
#endif
                return 0;
            }
            map[i]=(unsigned char)pixel;
        }
        /* Preflight truncated color tables before modifying destination. */
        if (n<colors) {
            for (i=0;i<scans;++i) for (x=0;x<(unsigned)width;++x) {
                off=(PAL_U32)i*stride+((PAL_U32)x*bpp)/8UL;
                shift=8u-bpp-((x*bpp)&7u);
                if ((((*pal_dib_byte(buffer,off,is_huge))>>shift)&mask)>=n) return 0;
            }
        }
#if defined(PAL_WIN31_BOOTTRACE)
        if (traced) {
            unsigned nonzero=0;
            for (off=0;off<bytes;++off)
                if ((*pal_dib_byte(buffer,off,is_huge)) && nonzero<65535u) ++nonzero;
            pal_boottrace_hex("DIB INPUT NONZERO BYTES",nonzero);
            pal_boottrace_hex("DIB MAP FIRST",map[0]);
            if (n>1u) pal_boottrace_hex("DIB MAP SECOND",map[1]);
        }
#endif
    } else if (fixed) {
        if(!pal_dib_fixed_get_table(&policy,d->surface.format,bpp,
                                    (unsigned)used,h,map)) return 0;
    } else {
        n=1u<<dbpp;
        if (dbpp!=1u && dbpp==bpp) {
            for (i=0;i<n;++i) map[i]=(unsigned char)i;
        } else {
            if (!PAL_FAR_FITS(translate,(PAL_U32)n)) return 0xffffu;
            for (i=0;i<n;++i) map[i]=(unsigned char)(table[i]&mask);
        }
    }
    (void)traced;
    for (i=0;i<scans;++i) {
        y=(unsigned)height-1u-(unsigned)start-i;
        if (get) for (off=0;off<stride;++off)
            *pal_dib_byte(buffer,(PAL_U32)i*stride+off,is_huge)=0;
        for (x=0;x<(unsigned)width;++x) {
            off=(PAL_U32)i*stride+((PAL_U32)x*bpp)/8UL;
            shift=8u-bpp-((x*bpp)&7u);
            if (!get) {
                v=((*pal_dib_byte(buffer,off,is_huge))>>shift)&mask;
                if (!rg_put_pixel(d,(int)x,(int)y,map[v])) return 0;
            } else {
                if (!rg_get_pixel(d,(int)x,(int)y,&pixel)) return 0;
                cell=pal_dib_byte(buffer,off,is_huge);
                if (bpp==8u) *cell=map[(unsigned)pixel];
                else *cell|=(unsigned char)(map[(unsigned)pixel]<<shift);
#if defined(PAL_WIN31_BOOTTRACE)
                if (save_op) {
                    v=(unsigned)pixel;
                    seen_src[v>>4]|=1u<<(v&15u);
                    v=map[v];
                    seen_out[v>>4]|=1u<<(v&15u);
                }
#endif
            }
        }
    }
#if defined(PAL_WIN31_BOOTTRACE)
    if (save_op && get) {
        /* Each word marks 16 consecutive indices; bit 0 is lowest. */
        for (i=0;i<16u;i+=8u) {
            sv[0]=save_op;
            for (v=0;v<8u;++v) sv[v+1u]=seen_src[i+v];
            pal_mask_words(i?"SAVE SRC HI":"SAVE SRC LO",sv,9u);
            for (v=0;v<8u;++v) sv[v+1u]=seen_out[i+v];
            pal_mask_words(i?"SAVE OUT HI":"SAVE OUT LO",sv,9u);
        }
    }
#endif
    return scans;
}
WORD FAR PASCAL DeviceBitmapBits(LPVOID dest, WORD get, WORD start, WORD scans,
                                  LPVOID data, LPVOID info, LPVOID drawmode,
                                  LPVOID translate)
{
    WORD result;
    int traced=0;
    unsigned save_op=0;
#if defined(PAL_WIN31_BOOTTRACE)
    int hang_traced=0;
    unsigned mask_op=0, mv[5], sv[9];
    PAL_BITMAP16 mask_bitmap;
#endif
    (void)drawmode;
#ifdef PAL_WIN31_S3
    pal_s3_vdd_sync();
#endif
#ifdef PAL_WIN31_ENH_HOOK
    pal_hook_sync();
#endif
#if defined(PAL_WIN31_BOOTTRACE)
    PAL_CURSOR_COUNT(pal_perf_dib);
    if (pal_hang_trace) {
        hang_traced=pal_ddi_trace_enter("DIB ENTER");
        if (hang_traced) {
            pal_boottrace_hex("DIB GET",get);
            pal_boottrace_hex("DIB START",start);
            pal_boottrace_hex("DIB SCANS",scans);
        }
    } else if (pal_render_trace && pal_dib_trace_budget) {
        --pal_dib_trace_budget;
        traced=1;
        pal_boottrace("DIB ENTER");
        pal_boottrace_hex("DIB GET",get);
        pal_boottrace_hex("DIB START",start);
        pal_boottrace_hex("DIB SCANS",scans);
        if (PAL_FAR_FITS(info,40UL)) {
            const unsigned char FAR *h=(const unsigned char FAR *)info;
            pal_boottrace_hex("DIB WIDTH",(unsigned)pal_dib_dword(h+4));
            pal_boottrace_hex("DIB HEIGHT",(unsigned)pal_dib_dword(h+8));
            pal_boottrace_hex("DIB BPP",pal_dib_word(h+14));
            pal_boottrace_hex("DIB COMPRESSION LO",pal_dib_word(h+16));
            pal_boottrace_hex("DIB COMPRESSION HI",pal_dib_word(h+18));
        }
    }
#endif
#if defined(PAL_WIN31_BOOTTRACE)
    if (pal_mask_trace && get<=1u && PAL_FAR_FITS(info,40UL) &&
        pal_mask_small(dest,&mask_bitmap)) {
        mask_op=pal_mask_begin();
        if (mask_op) {
            mv[0]=mask_op; mv[1]=get; mv[2]=start; mv[3]=scans;
            mv[4]=pal_dib_word((const unsigned char FAR *)info+14u);
            pal_mask_words("MASK DIB",mv,5u);
            pal_mask_sample("MASK BEFORE",mask_op,&mask_bitmap);
        }
    }
    if (mask_op) traced=1;
#endif
#if defined(PAL_WIN31_BOOTTRACE)
    if (pal_save_trace && get) {
        if (pal_save_serial<PAL_SAVE_TRACE_MAX) {
            const unsigned char FAR *h=(const unsigned char FAR *)info;
            save_op=++pal_save_serial;
            sv[0]=save_op; sv[1]=get; sv[2]=start; sv[3]=scans;
            sv[4]=(unsigned)(data!=0); sv[5]=(unsigned)(translate!=0);
            sv[6]=sv[7]=sv[8]=0xffffu;
            if (PAL_FAR_FITS(info,40UL)) {
                sv[6]=pal_dib_word(h+14u);
                sv[7]=pal_dib_word(h+16u);
                sv[8]=pal_dib_word(h+32u);
            }
            pal_mask_words("SAVE GET",sv,9u);
        } else if (pal_save_dropped!=0xffffu) ++pal_save_dropped;
    }
#endif
    result=pal_win16_dib_impl(dest,get,start,scans,data,info,translate,traced,save_op);
#if defined(PAL_WIN31_BOOTTRACE)
    if(pal_fixed_dib_budget && pal_active_host &&
       pal_active_host->device.surface.format==RG_FMT_INDEX4) {
        --pal_fixed_dib_budget;
        pal_boottrace_hex("FIXED DIB GET",get);
        if(PAL_FAR_FITS(info,40UL))
            pal_boottrace_hex("FIXED DIB BPP",pal_dib_word((const unsigned char FAR *)info+14u));
        pal_boottrace_hex("FIXED DIB SCANS",scans);
        pal_boottrace_hex("FIXED DIB RETURN",result);
    }
    if (save_op) {
        sv[0]=save_op; sv[1]=result;
        pal_mask_words("SAVE RESULT",sv,2u);
    }
#endif
#if defined(PAL_WIN31_BOOTTRACE)
    if (pal_op_trace) {
        unsigned v[PAL_OP_FIELDS];
        v[0]=(result && result!=0xffffu)?pal_draw_target(dest):0xffffu;
        v[1]=get; v[2]=0xffffu;
        v[3]=pal_op_bucket(start); v[4]=pal_op_bucket(scans);
        v[5]=(data!=0); v[6]=(translate!=0); v[7]=result==0xffffu?0xffffu:
            (result==0u?0u:(result==scans?1u:2u));
        pal_op_record(2u,v);
    }
    if (traced || hang_traced) pal_boottrace_hex("DIB RETURN",result);
    if (mask_op) {
        pal_mask_sample("MASK AFTER",mask_op,&mask_bitmap);
        pal_mask_result(mask_op,result);
    }
#endif
    return result;
}
/* GDI creates ordinary memory DDBs itself. VGA @20 has a zero-argument
 * far stub; no device-resident allocation is advertised. */
WORD FAR PASCAL CreateDIBitmap(void)
{
    return 0;
}

/* The Win3.x DRAWMODE begins with Rop2, bkMode, bkColor (physical
 * DWORD) and TextColor (physical DWORD). For mixed-depth bitmap blits
 * we need both physical indices. Return failure for absent/invalid data;
 * never guess colors when a conversion would change the result. */
static int pal_win16_read_mode_colors(LPVOID mode,PAL_DDIDrawMode *m)
{
    const WORD FAR *w=(const WORD FAR *)mode;
    rg_pixel fg,bg;
    if (!m || !PAL_FAR_FITS(mode,12UL) || !pal_active_host) return 0;
    m->rop2=w[0]; m->background_mode=w[1];
    m->background=(PAL_U32)w[2] | ((PAL_U32)w[3]<<16);
    m->text=(PAL_U32)w[4] | ((PAL_U32)w[5]<<16);
    if (!pal_ddi_draw_colors(pal_active_host->device.surface.format,m,&fg,&bg)) {
#if defined(PAL_WIN31_BOOTTRACE)
        if (pal_mode_fail_budget) {
            --pal_mode_fail_budget;
            pal_boottrace_hex("MODE REJECT BG LO",(unsigned)m->background);
            pal_boottrace_hex("MODE REJECT BG HI",(unsigned)(m->background>>16));
            pal_boottrace_hex("MODE REJECT FG LO",(unsigned)m->text);
            pal_boottrace_hex("MODE REJECT FG HI",(unsigned)(m->text>>16));
        }
#endif
        return 0;
    }
    return 1;
}
static int pal_win16_mode_colors(LPVOID mode,unsigned *text,unsigned *background)
{
    PAL_DDIDrawMode m;
    if(!text || !background || !pal_win16_read_mode_colors(mode,&m)) return 0;
    *text=(unsigned)m.text; *background=(unsigned)m.background;
    return 1;
}


/* Standard Win3.x raster-font text. Glyphs remain in GDI's own FAR font
 * segment; the shared text renderer consumes only verified column-major
 * bytes via a small callback. We intentionally do not advertise RC_BIGFONT,
 * TrueType sparse glyphs, rotation, or font-synthesis capabilities. */
typedef struct PAL_Win16FontBytes {
    PAL_U16 selector;
    PAL_U16 base;
} PAL_Win16FontBytes;

static rg_u8 pal_win16_font_read(void *context, rg_offset offset)
{
    PAL_Win16FontBytes *font=(PAL_Win16FontBytes *)context;
    const rg_u8 FAR *p=(const rg_u8 FAR *)MK_FP(font->selector,
                          (unsigned)((PAL_U32)font->base+(PAL_U32)offset));
    return *p;
}

/* Glyph offsets are segment-relative, unlike FONTINFO field offsets. */
static rg_u8 pal_win16_glyph_read(void *context, rg_offset offset)
{
    PAL_Win16FontBytes *font=(PAL_Win16FontBytes *)context;
    const rg_u8 FAR *p=(const rg_u8 FAR *)MK_FP(font->selector,
                                               (unsigned)offset);
    return *p;
}

static int pal_win16_rect(LPVOID source, RG_Rect *rect)
{
    const short FAR *p;
    if (!source || !rect ||
        (PAL_U32)(PAL_U16)FP_OFF(source)+8UL>65536UL) return 0;
    p=(const short FAR *)source;
    rect->left=p[0]; rect->top=p[1];
    rect->right=p[2]; rect->bottom=p[3];
    return rect->left<=rect->right && rect->top<=rect->bottom;
}

/* Return x-extent in low word and y-extent in high word. Error is the
 * documented 80000000h sentinel. A width > 32767 clamps to 32767. */
static DWORD pal_win16_text(LPVOID dest, short x, short y,
                            LPVOID clip_rect, LPSTR text, short count,
                            LPVOID font_address, LPVOID drawmode,
                            LPVOID text_transform, LPVOID widths,
                            LPVOID opaque_rect, WORD options)
{
    RG_Device mem, *target;
    PAL_DDIBitmapStorage bits;
    PAL_Win16FontBytes fb;
    PAL_Font16 font;
    RG_Glyph glyph;
    RG_Rect clip, opaque, text_box;
    RG_Rect *clip_use=0;
    const short FAR *mode=(const short FAR *)drawmode;
    const short FAR *dx=(const short FAR *)widths;
    const unsigned char FAR *str=(const unsigned char FAR *)text;
    unsigned n,i,bgmode,code;
    rg_pixel fg,bg;
    PAL_DDIDrawMode colors;
    long cursor, next, minimum, maximum, advance;
    long space_adjust, min_end, max_end;
    int pass;
    (void)text_transform; /* string precision, no arbitrary rotation */
    if ((options & (WORD)~6u) != 0u) return pal_text_fail(101u);
    if (!pal_active_host || !dest) return pal_text_fail(102u);
    if (!pal_win16_device(dest,&mem,&bits,&target)) return pal_text_fail(103u);
#if defined(PAL_WIN31_BOOTTRACE)
    if (pal_draw_trace && count>=0 && PAL_FAR_FITS(drawmode,12UL)) {
        unsigned v[9];
        const WORD FAR *w=(const WORD FAR *)drawmode;
        v[0]=pal_draw_target(dest); v[1]=count==0 ? 0u : 1u;
        v[2]=options; v[3]=w[0]; v[4]=w[1];
        v[5]=w[2]; v[6]=w[3]; v[7]=w[4]; v[8]=w[5];
        pal_draw_record(2u,"DRAW TEXT",v,9u);
        /* Win3.1 DRAWMODE has logical RGB values at +24/+28.
         * Compare these with physical inputs before any conversion.
         * The DDK requires the full structure for GDI text calls. */
        if (PAL_FAR_FITS(drawmode,32UL)) {
            unsigned lv[11];
            lv[0]=v[0]; lv[1]=v[1]; lv[2]=v[2];
            lv[3]=w[2]; lv[4]=w[3]; lv[5]=w[4]; lv[6]=w[5];
            lv[7]=w[12]; lv[8]=w[13]; lv[9]=w[14]; lv[10]=w[15];
            pal_draw_record(5u,"DRAW LOGICAL",lv,11u);
        }
    }
#endif
    if (!pal_win16_read_mode_colors(drawmode,&colors) ||
        !pal_ddi_text_colors(pal_active_host->device.surface.format,target->surface.format,
                            &colors,&fg,&bg)) return pal_text_fail(104u);
    if ((PAL_U32)(PAL_U16)FP_OFF(drawmode)+24UL>65536UL) return pal_text_fail(105u);
    bgmode=(unsigned)mode[1];
    if (bgmode!=1u && bgmode!=2u) return pal_text_fail(1u);
    if (clip_rect) {
        if (!pal_win16_rect(clip_rect,&clip)) return pal_text_fail(2u);
        clip_use=&clip;
    }
    if (options & 6u) {
        if (!opaque_rect || !pal_win16_rect(opaque_rect,&opaque))
            return pal_text_fail(3u);
        if (options & 4u) {
            if (!clip_use) { clip=opaque; clip_use=&clip; }
            else {
                if (clip.left<opaque.left) clip.left=opaque.left;
                if (clip.top<opaque.top) clip.top=opaque.top;
                if (clip.right>opaque.right) clip.right=opaque.right;
                if (clip.bottom>opaque.bottom) clip.bottom=opaque.bottom;
                /* Both inputs were individually validated. Their
                 * intersection may be empty on either axis. Represent
                 * that as a zero-area rectangle, not reversed bounds.
                 * The shared renderer rejects malformed input, but a
                 * valid empty clip must succeed without writing pixels. */
                if (clip.right<clip.left) clip.right=clip.left;
                if (clip.bottom<clip.top) clip.bottom=clip.top;
            }
        }
    }
    if (count==0) {
        /* DDK: zero characters without ETO_OPAQUE generate no output.
         * Keep the documented sentinel but do not spend the error budget. */
        if (!(options & 2u)) return 0x80000000UL;
        pal_cursor_exclude_bounds(target,opaque.left,opaque.top,
                                  opaque.right,opaque.bottom,clip_use);
        return rg_gdi_text_fill(target,opaque,clip_use,bg) ?
               1UL : pal_text_fail(5u);
    }
    if (count == (-32767-1)) return pal_text_fail(6u);
    n=(unsigned)(count<0 ? -count : count);
    if (!text || !font_address || !n ||
        (PAL_U32)(PAL_U16)FP_OFF(text)+(PAL_U32)n>65536UL ||
        (widths && (PAL_U32)(PAL_U16)FP_OFF(widths)+
                      (PAL_U32)n*2UL>65536UL))
        return pal_text_fail(7u);
    fb.selector=(PAL_U16)FP_SEG(font_address);
    fb.base=(PAL_U16)FP_OFF(font_address);
    if (!pal_font16_open(&font,pal_win16_font_read,&fb,
                          65536UL-(PAL_U32)fb.base))
        return pal_text_fail(8u);
#if defined(PAL_WIN31_BOOTTRACE)
    {
        static unsigned font_base_budget=8u;
        if (pal_render_trace && font_base_budget) {
            --font_base_budget;
            pal_boottrace_hex("FONT SEGMENT BASE OFFSET",fb.base);
            pal_boottrace_hex("FONT FIRST INPUT CHAR",(unsigned)str[0]);
            pal_boottrace_hex("FONT FIRST CHAR",font.first);
        }
    }
#endif
    /* Two passes: check EVERY glyph/advance before any pixel changes.
     * This also makes width-only calls fully read-only. */
    cursor=(long)x; minimum=cursor; maximum=cursor;
    for (pass=0;pass<2;++pass) {
        cursor=(long)x; minimum=cursor; maximum=cursor;
        for (i=0;i<n;++i) {
            code=(unsigned)str[i];
            if (!pal_font16_glyph(&font,pal_win16_font_read,&fb,code,&glyph)) {
#if defined(PAL_WIN31_BOOTTRACE)
                if (pal_text_fail_budget) {
                    rg_offset entry;
                    unsigned actual;
                    actual=(code<font.first || code>font.last) ?
                           font.default_char : code;
                    entry=PAL_FONT16_CHARTABLE_OFFSET+
                          (rg_offset)(actual-font.first)*4UL;
                    pal_boottrace_hex("FONT BASE",fb.base);
                    pal_boottrace_hex("FONT FIRST",font.first);
                    pal_boottrace_hex("FONT LAST",font.last);
                    pal_boottrace_hex("FONT MAX WIDTH",font.max_width);
                    pal_boottrace_hex("FONT FIXED WIDTH",font.fixed_width);
                    pal_boottrace_hex("FONT HEIGHT",font.height);
                    pal_boottrace_hex("FONT CHAR",actual);
                    if (entry+4UL<=font.segment_bytes) {
                        pal_boottrace_hex("FONT ENTRY WIDTH",
                            (unsigned)pal_win16_font_read(&fb,entry) |
                            ((unsigned)pal_win16_font_read(&fb,entry+1UL)<<8));
                        pal_boottrace_hex("FONT ENTRY OFFSET",
                            (unsigned)pal_win16_font_read(&fb,entry+2UL) |
                            ((unsigned)pal_win16_font_read(&fb,entry+3UL)<<8));
                    }
                }
#endif
                return pal_text_fail(9u);
            }
            if (cursor< -32768L || cursor>32767L) return pal_text_fail(10u);
            min_end=cursor;
            max_end=cursor+(long)glyph.width;
            if (min_end<minimum) minimum=min_end;
            if (max_end>maximum) maximum=max_end;
            advance=widths ? (long)dx[i] : (long)glyph.width;
            advance+=(long)mode[11]; /* CharExtra at DRAWMODE +22 */
            if (code==font.break_char) advance+=(long)mode[7];
            next=cursor+advance;
            if (next < -32768L || next>32767L) return pal_text_fail(11u);
            if (next<minimum) minimum=next;
            if (next>maximum) maximum=next;
            if (pass==1 && count>0 &&
                !rg_gdi_text_glyph(target,(int)cursor,y,clip_use,&glyph,
                                   pal_win16_glyph_read,&fb,fg)) {
#if defined(PAL_WIN31_BOOTTRACE)
                /* Only on bounded failure, never on the hot path. */
                if (pal_text_fail_budget) {
                    pal_boottrace_hex("TEXT GLYPH FAIL OPTIONS",options);
                    pal_boottrace_hex("TEXT GLYPH FAIL COUNT",(unsigned)count);
                    pal_boottrace_hex("TEXT GLYPH FAIL X",(unsigned)cursor);
                    pal_boottrace_hex("TEXT GLYPH FAIL Y",(unsigned)y);
                    pal_boottrace_hex("TEXT GLYPH FAIL WIDTH",glyph.width);
                    pal_boottrace_hex("TEXT GLYPH FAIL HEIGHT",glyph.height);
                    pal_boottrace_hex("TEXT GLYPH FAIL FG",fg);
                    pal_boottrace_hex("TEXT GLYPH FAIL FORMAT",target->surface.format);
                    pal_boottrace_hex("TEXT GLYPH FAIL DEST W",target->surface.width);
                    pal_boottrace_hex("TEXT GLYPH FAIL DEST H",target->surface.height);
                    if (clip_use) {
                        pal_boottrace_hex("TEXT GLYPH FAIL CLIP L",(unsigned)clip.left);
                        pal_boottrace_hex("TEXT GLYPH FAIL CLIP T",(unsigned)clip.top);
                        pal_boottrace_hex("TEXT GLYPH FAIL CLIP R",(unsigned)clip.right);
                        pal_boottrace_hex("TEXT GLYPH FAIL CLIP B",(unsigned)clip.bottom);
                    }
                }
#endif
                return pal_text_fail(12u);
            }
            cursor=next;
        }
        if (pass==0) {
            if ((long)y+(long)font.height>32767L ||
                minimum < -32768L || maximum>32767L) return pal_text_fail(13u);
            if (count<0) break; /* measure, do not draw */
            text_box.left=(int)minimum;
            text_box.top=y;
            text_box.right=(int)maximum;
            text_box.bottom=(int)((long)y+(long)font.height);
            pal_cursor_exclude_bounds(target,text_box.left,text_box.top,
                                      text_box.right,text_box.bottom,clip_use);
            if (options & 2u)
                pal_cursor_exclude_bounds(target,opaque.left,opaque.top,
                                          opaque.right,opaque.bottom,clip_use);
            /* Opaque rectangle is independent of DRAWMODE background mode.
             * In normal opaque mode, fill the string's full bounding box. */
            if (options & 2u) {
                if (!rg_gdi_text_fill(target,opaque,clip_use,bg))
                    return pal_text_fail(14u);
            } else if (bgmode==2u) {
                if (!rg_gdi_text_fill(target,text_box,clip_use,bg))
                    return pal_text_fail(15u);
            }
        }
    }
    space_adjust=maximum-minimum;
    if (space_adjust<0L) space_adjust=0L;
    if (space_adjust>32767L) space_adjust=32767L;
    return ((DWORD)(WORD)font.height<<16) | (DWORD)(WORD)space_adjust;
}

#if defined(PAL_WIN31_BOOTTRACE)
static DWORD FAR PASCAL pal_trace_impl_ExtTextOut(LPVOID dest, short x, short y,
                            LPVOID clip_rect, LPSTR text, short count,
                            LPVOID font, LPVOID drawmode,
                            LPVOID text_transform, LPVOID widths,
                            LPVOID opaque_rect, WORD options)
#else
DWORD FAR PASCAL ExtTextOut(LPVOID dest, short x, short y,
                            LPVOID clip_rect, LPSTR text, short count,
                            LPVOID font, LPVOID drawmode,
                            LPVOID text_transform, LPVOID widths,
                            LPVOID opaque_rect, WORD options)
#endif
{
    DWORD result;
    if (count>=0 && (count>0 || (options&2u))) pal_cursor_draw_hold();
    result=pal_win16_text(dest,x,y,clip_rect,text,count,font,drawmode,
                          text_transform,widths,opaque_rect,options);
    if (count>=0 && (count>0 || (options&2u))) pal_cursor_draw_end();
    return result;
}
#if defined(PAL_WIN31_BOOTTRACE)
DWORD FAR PASCAL ExtTextOut(LPVOID dest, short x, short y,
                            LPVOID clip_rect, LPSTR text, short count,
                            LPVOID font, LPVOID drawmode,
                            LPVOID text_transform, LPVOID widths,
                            LPVOID opaque_rect, WORD options)
{
    DWORD result;
    int traced = pal_ddi_trace_enter("DDI ExtTextOut ENTER");
    PAL_CURSOR_COUNT(pal_perf_text);
    if (traced) {
        pal_boottrace_hex("TEXT COUNT",(unsigned)count);
        pal_boottrace_hex("TEXT OPTIONS",(unsigned)options);
    }
    result = pal_trace_impl_ExtTextOut(dest, x, y, clip_rect, text, count, font, drawmode, text_transform, widths, opaque_rect, options);
    if (traced) pal_boottrace_hex("DDI ExtTextOut RETURN LO", (unsigned)result);
    if (traced) pal_boottrace_hex("DDI ExtTextOut RETURN HI", (unsigned)(result >> 16));
    return result;
}
#endif

/* Legacy DDI @11 is mandatory for pre-GDI20 clients; share exactly
 * the same checked implementation, without extended opaque options. */
#if defined(PAL_WIN31_BOOTTRACE)
static DWORD FAR PASCAL pal_trace_impl_StrBlt(LPVOID dest, short x, short y,
                         LPVOID clip_rect, LPSTR text, short count,
                         LPVOID font, LPVOID drawmode, LPVOID text_transform)
#else
DWORD FAR PASCAL StrBlt(LPVOID dest, short x, short y,
                         LPVOID clip_rect, LPSTR text, short count,
                         LPVOID font, LPVOID drawmode, LPVOID text_transform)
#endif
{
    DWORD result;
    if (count>0) pal_cursor_draw_hold();
    result=pal_win16_text(dest,x,y,clip_rect,text,count,font,drawmode,
                          text_transform,0,0,0);
    if (count>0) pal_cursor_draw_end();
    return result;
}
#if defined(PAL_WIN31_BOOTTRACE)
DWORD FAR PASCAL StrBlt(LPVOID dest, short x, short y,
                         LPVOID clip_rect, LPSTR text, short count,
                         LPVOID font, LPVOID drawmode, LPVOID text_transform)
{
    DWORD result;
    int traced = pal_ddi_trace_enter("DDI StrBlt ENTER");
    PAL_CURSOR_COUNT(pal_perf_text);
    result = pal_trace_impl_StrBlt(dest, x, y, clip_rect, text, count, font, drawmode, text_transform);
    if (traced) pal_boottrace_hex("DDI StrBlt RETURN LO", (unsigned)result);
    if (traced) pal_boottrace_hex("DDI StrBlt RETURN HI", (unsigned)(result >> 16));
    return result;
}
#endif

#if defined(PAL_WIN31_BOOTTRACE)
/* Independent budget: capture startup bitmap preparation, including the
 * 32x64 transfers that may build cursor AND/XOR masks.  Read ONLY validated
 * memory bitmaps, never screen VRAM.  Exact counts for small rectangles;
 * larger rectangles are sampled and the step is logged explicitly. */
static unsigned pal_bitmap_trace_budget=96u;
static void pal_trace_bitmap_region(RG_Device *d, PAL_Win16Bits *bits,
                                    int x,int y,int w,int h)
{
    long l=x,t=y,r=l+(long)w,b=t+(long)h,xx,yy;
    unsigned n=0, nonzero=0, hash=0, step=1u;
    rg_pixel pixel;
    if (l<0) l=0;
    if (t<0) t=0;
    if (r>(long)d->surface.width) r=d->surface.width;
    if (b>(long)d->surface.height) b=d->surface.height;
    pal_boottrace_hex("BMP BPP",rg_pixel_bits(d->surface.format));
    pal_boottrace_hex("BMP WIDTH",d->surface.width);
    pal_boottrace_hex("BMP HEIGHT",d->surface.height);
    pal_boottrace_hex("BMP STRIDE",(unsigned)d->surface.stride);
    pal_boottrace_hex("BMP BITS SEL",(unsigned)(bits->address>>16));
    pal_boottrace_hex("BMP BITS OFF",(unsigned)bits->address);
    if (!bits->segment_bytes && d->surface.capacity<=8192UL) {
        const unsigned char FAR *raw=(const unsigned char FAR *)MK_FP(
            (unsigned)(bits->address>>16),(unsigned)(bits->address&65535UL));
        unsigned raw_nonzero=0, j;
        for (j=0;j<(unsigned)d->surface.capacity;++j)
            if (raw[j]) ++raw_nonzero;
        pal_boottrace_hex("BMP DIRECT NONZERO BYTES",raw_nonzero);
    }
    pal_boottrace_hex("BMP REGION X",(unsigned)x);
    pal_boottrace_hex("BMP REGION Y",(unsigned)y);
    if (l<r && t<b) {
        while (pal_diag_sample_large(r-l,b-t,step))
            step*=2u;
        for (yy=t;yy<b;yy+=step) for (xx=l;xx<r;xx+=step) {
            if (!rg_get_pixel(d,(int)xx,(int)yy,&pixel)) continue;
            ++n;
            if (pixel) ++nonzero;
            hash=(unsigned)(((unsigned)(hash*33u)+pixel)&65535UL);
        }
    }
    pal_boottrace_hex("BMP SAMPLE STEP",step);
    pal_boottrace_hex("BMP SAMPLE PIXELS",n);
    pal_boottrace_hex("BMP NONZERO",nonzero);
    pal_boottrace_hex("BMP HASH",hash);
}
#endif

/* FAR DRAWMODE access is needed only for cached monochrome tiles. */
static int pal_win16_resolve_brush(const PAL_ObjectPolicy *policy,RG_Brush *b,
                                   RG_Device *d,LPVOID mode)
{
    PAL_DDIDrawMode colors;
    const PAL_DDIDrawMode *cp=0;
    if(b->style==RG_BRUSH_PATTERN && b->pattern_depth==1u) {
        if(!pal_win16_read_mode_colors(mode,&colors)) return 0;
        cp=&colors;
    }
    return pal_ddi_brush_resolve_inplace(policy,d->surface.format,b,cp);
}

/* Preserve solid-pattern fast paths, otherwise resolve the owned tile. */
static int pal_win16_pattern(LPVOID brush,RG_Device *d,LPVOID mode,
                             RG_Brush *b,unsigned *value)
{
    PAL_ObjectPolicy policy;
    unsigned i;
    const unsigned char FAR *from;
    unsigned char *to;
    if (!brush || !PAL_FAR_FITS(brush,sizeof(*b)) || !pal_win16_policy(&policy)) return 0;
    from=(const unsigned char FAR *)brush; to=(unsigned char *)b;
    for(i=0;i<sizeof(*b);++i) to[i]=from[i];
    if(b->style!=RG_BRUSH_PATTERN && b->style!=RG_BRUSH_SOLID) return 0;
    if(!pal_win16_resolve_brush(&policy,b,d,mode)) return 0;
    *value=(unsigned)b->foreground;
    return 1;
}

/* DDK: BitBlt(dest,dx,dy,src,sx,sy,w,h,rop,brush,drawmode).
 * Same-screen keeps the existing hardware blit path. All 1/8bpp
 * memory combinations use shared software/hardware RG_Device operations.
 * Solid and 8x8 bitmap-pattern ROP3 are supported; hatch BitBlt is pending. */
static BOOL pal_win16_bitblt_impl(LPVOID dest, short dx, short dy,
                       LPVOID src, short sx, short sy,
                       short width, short height, DWORD rop,
                       LPVOID brush, LPVOID drawmode)
{
    PAL_U32 dt, st=0;
    PAL_DDIBitmapStorage dbits, sbits;
    RG_Device dmem, smem, *d, *s=0;
    unsigned text=0, background=0, pattern=0;
    RG_Brush resolved;
    const RG_Brush *tile=0;
    unsigned code=rg_gdi_rop3_code((unsigned long)rop);
    int needs_pattern=(code&15u)!=(code>>4);
    int needs_source=(code&0x33u)!=((code>>2)&0x33u);
    BOOL result;
#if defined(PAL_WIN31_BOOTTRACE)
    int trace_bitmap=0;
#endif
    if (!pal_active_host || !dest || width <= 0 || height <= 0)
        return FALSE;
    dt=pal_ddi_far_token((PAL_U16)FP_SEG(dest),(PAL_U16)FP_OFF(dest));
    /* Never resolve source operands when the truth table ignores them. */
    if (needs_source) {
        if (!src) return FALSE;
        st=pal_ddi_far_token((PAL_U16)FP_SEG(src),(PAL_U16)FP_OFF(src));
        if (!needs_pattern && dt==pal_active_host->ddi.screen_token && dt==st)
            return pal_screen_host_bitblt(pal_active_host,dt,dx,dy,st,sx,sy,
                                          width,height,(unsigned long)rop)
                       ? TRUE : FALSE;
    }
    if (!pal_win16_device(dest,&dmem,&dbits,&d)) return FALSE;
    if (needs_source) {
        if (!pal_win16_device(src,&smem,&sbits,&s)) return FALSE;
        s=pal_ddi_alias_source(d,d==&pal_active_host->device?0:&dbits,
            s,s==&pal_active_host->device?0:&sbits,dt==st);
        if (!s) return FALSE;
        if (d->surface.format!=s->surface.format &&
            !pal_win16_mode_colors(drawmode,&text,&background)) return FALSE;
    }
    if (needs_pattern) {
        if (!pal_win16_pattern(brush,d,drawmode,&resolved,&pattern)) return FALSE;
        if (resolved.style==RG_BRUSH_PATTERN) tile=&resolved;
    }
#if defined(PAL_WIN31_BOOTTRACE)
    if (pal_draw_trace && (s ? (d->surface.format!=s->surface.format || needs_pattern) :
        (d->surface.width>=128 && d->surface.height>=128 && d!=&pal_active_host->device))) {
        unsigned v[6];
        v[0]=pal_draw_target(dest); v[1]=s?pal_draw_target(src):0xffffu; v[2]=code;
        v[3]=s && d->surface.format!=s->surface.format?text:0xffffu;
        v[4]=s && d->surface.format!=s->surface.format?background:0xffffu;
        v[5]=needs_pattern?(tile?0xfffeu:pattern):0xffffu;
        pal_draw_record(4u,"DRAW BLT",v,6u);
    }
    if (s && !needs_pattern && pal_render_trace && pal_bitmap_trace_budget &&
        d!=&pal_active_host->device && s!=&pal_active_host->device &&
        d->surface.format!=RG_FMT_INDEX4 && s->surface.format!=RG_FMT_INDEX4) {
        --pal_bitmap_trace_budget;
        trace_bitmap=1;
        pal_boottrace("BMP TRANSFER BEFORE");
        pal_boottrace_hex("BMP ROP3",code);
        pal_boottrace_hex("BMP COPY WIDTH",(unsigned)width);
        pal_boottrace_hex("BMP COPY HEIGHT",(unsigned)height);
        pal_boottrace_hex("BMP TEXT",text);
        pal_boottrace_hex("BMP BACKGROUND",background);
        pal_boottrace("BMP SOURCE");
        pal_trace_bitmap_region(s,s==d?&dbits.packed.map:&sbits.packed.map,sx,sy,width,height);
    }
#endif
    result=rg_gdi_blit_resolved(d,s,dx,dy,sx,sy,width,height,
                              (unsigned long)rop,pattern,tile,text,background)?TRUE:FALSE;
#if defined(PAL_WIN31_BOOTTRACE)
    if (trace_bitmap) {
        pal_boottrace_hex("BMP RESULT",(unsigned)result);
        pal_boottrace("BMP DEST AFTER");
        pal_trace_bitmap_region(d,&dbits.packed.map,dx,dy,width,height);
    }
#endif
    return result;
}

#if defined(PAL_WIN31_BOOTTRACE)
static BOOL FAR PASCAL pal_trace_impl_BitBlt(LPVOID dest, short dx, short dy,
                       LPVOID src, short sx, short sy,
                       short width, short height, DWORD rop,
                       LPVOID brush, LPVOID drawmode)
#else
BOOL FAR PASCAL BitBlt(LPVOID dest, short dx, short dy,
                       LPVOID src, short sx, short sy,
                       short width, short height, DWORD rop,
                       LPVOID brush, LPVOID drawmode)
#endif
{
    BOOL result;
    /* Hold the compositor even for memory-only operations; hide only if
     * a screen source or destination overlaps the saved-under rectangle. */
    if (pal_active_host && pal_win16_cursor.screen==&pal_active_host->device) {
        pal_cursor16_hold(&pal_win16_cursor);
        if (dest && pal_ddi_far_token((PAL_U16)FP_SEG(dest),
             (PAL_U16)FP_OFF(dest))==pal_active_host->ddi.screen_token)
            pal_cursor16_exclude_rect(&pal_win16_cursor,dx,dy,width,height);
        if (src && pal_ddi_far_token((PAL_U16)FP_SEG(src),
             (PAL_U16)FP_OFF(src))==pal_active_host->ddi.screen_token)
            pal_cursor16_exclude_rect(&pal_win16_cursor,sx,sy,width,height);
    }
    result=pal_win16_bitblt_impl(dest,dx,dy,src,sx,sy,width,height,
                                 rop,brush,drawmode);
    pal_cursor_draw_end();
    return result;
}
#if defined(PAL_WIN31_BOOTTRACE)
BOOL FAR PASCAL BitBlt(LPVOID dest, short dx, short dy,
                       LPVOID src, short sx, short sy,
                       short width, short height, DWORD rop,
                       LPVOID brush, LPVOID drawmode)
{
    BOOL result;
    int traced = pal_ddi_trace_enter("DDI BitBlt ENTER");
    PAL_BITMAP16 md,ms,cd,cs;
    unsigned control_op=0,ckd=0,cks=0,cv[9];
    unsigned mask_op=0, mv[9], code=rg_gdi_rop3_code((unsigned long)rop);
    int ds=0,ss=0;
    if (pal_mask_trace && width>0 && height>0 && dest) {
        ds=pal_mask_small(dest,&md);
        if ((code&0x33u)!=((code>>2)&0x33u) && src)
            ss=pal_mask_small(src,&ms);
        if (ds || ss) mask_op=pal_mask_begin();
        if (mask_op) {
            mv[0]=mask_op; mv[1]=code; mv[2]=(unsigned)dx; mv[3]=(unsigned)dy;
            mv[4]=(unsigned)sx; mv[5]=(unsigned)sy; mv[6]=(unsigned)width;
            mv[7]=(unsigned)height; mv[8]=(unsigned)(brush!=0);
            pal_mask_words("MASK BLT",mv,9u);
            if (ss) pal_mask_sample("MASK SRC",mask_op,&ms);
            if (ds) pal_mask_sample("MASK BEFORE",mask_op,&md);
            if (ds && md.bmBitsPixel==1u &&
                (code&0x33u)==((code>>2)&0x33u) &&
                (code&15u)!=(code>>4))
                pal_mask_objects(mask_op,0,brush,0);
            /* Only read colors where the real DDI consumes the DRAWMODE. */
            if (ds && ss && md.bmBitsPixel!=ms.bmBitsPixel &&
                PAL_FAR_FITS(drawmode,12UL)) {
                const WORD FAR *w=(const WORD FAR *)drawmode;
                mv[0]=mask_op; mv[1]=w[2]; mv[2]=w[3]; mv[3]=w[4]; mv[4]=w[5];
                pal_mask_words("MASK MODE",mv,5u);
            }
        }
    }
    if (pal_control_trace && dest && pal_control_size(width,height)) {
        if (pal_control_serial==PAL_CONTROL_TRACE_MAX) {
            if (pal_control_dropped!=0xffffu) ++pal_control_dropped;
        } else {
            control_op=++pal_control_serial;
            ckd=pal_control_operand(dest,&cd);
            if ((code&0x33u)!=((code>>2)&0x33u))
                cks=pal_control_operand(src,&cs);
            cv[0]=control_op; cv[1]=code; cv[2]=(unsigned)dx; cv[3]=(unsigned)dy;
            cv[4]=(unsigned)sx; cv[5]=(unsigned)sy; cv[6]=(unsigned)width;
            cv[7]=(unsigned)height; cv[8]=(unsigned)(brush!=0);
            pal_mask_words("CTRL BLT",cv,9u);
            pal_control_region("CTRL SRC",control_op,cks,&cs,sx,sy,width,height);
            pal_control_region("CTRL DST",control_op,ckd,&cd,dx,dy,width,height);
            /* Record DRAWMODE exactly when a mixed-format transfer needs it.
             * Do not read it for unrelated or source-independent operations. */
            if ((ckd==2u || (ckd==1u && pal_ddi_memory_bitmap_ok(&cd))) &&
                (cks==2u || (cks==1u && pal_ddi_memory_bitmap_ok(&cs))) &&
                (ckd==2u?8u:cd.bmBitsPixel)!=(cks==2u?8u:cs.bmBitsPixel) &&
                PAL_FAR_FITS(drawmode,12UL)) {
                const WORD FAR *w=(const WORD FAR *)drawmode;
                cv[0]=control_op; cv[1]=w[2]; cv[2]=w[3];
                cv[3]=w[4]; cv[4]=w[5]; cv[5]=w[1];
                pal_mask_words("CTRL MODE",cv,6u);
            }
        }
    }
    PAL_CURSOR_COUNT(pal_perf_blt);
    if (traced) {
        pal_boottrace_hex("BLT ROP3", (unsigned)((rop >> 16) & 255UL));
        pal_boottrace_hex("BLT SRC PRESENT", (unsigned)(src != 0));
        pal_boottrace_hex("BLT BRUSH PRESENT", (unsigned)(brush != 0));
        pal_boottrace_hex("BLT WIDTH", (unsigned)width);
        pal_boottrace_hex("BLT HEIGHT", (unsigned)height);
        pal_boottrace_hex("BLT DEST SCREEN", (unsigned)(pal_active_host && dest &&
           pal_ddi_far_token((PAL_U16)FP_SEG(dest),(PAL_U16)FP_OFF(dest)) == pal_active_host->ddi.screen_token));
    }
    result = pal_trace_impl_BitBlt(dest, dx, dy, src, sx, sy, width, height, rop, brush, drawmode);
    if (pal_op_trace) pal_op_blt(dest,src,width,height,code,brush,result);
    if (traced) pal_boottrace_hex("DDI BitBlt RETURN LO", (unsigned)result);
    if (mask_op) {
        if (ds) pal_mask_sample("MASK AFTER",mask_op,&md);
        pal_mask_result(mask_op,(unsigned)result);
    }
    if (control_op) {
        if (ckd==1u)
            pal_control_region("CTRL AFTER",control_op,ckd,&cd,dx,dy,width,height);
        cv[0]=control_op; cv[1]=(unsigned)result;
        pal_mask_words("CTRL RESULT",cv,2u);
    }
    return result;
}
#endif

/* Pixel and ScanLR share the same validated device binding as BitBlt
 * and Output. Memory operations never touch the screen cursor. */
#if defined(PAL_WIN31_BOOTTRACE)
static void pal_point_trace(unsigned op, RG_Device *target, unsigned huge_bits,
                            int x,int y,PAL_U32 color,unsigned mode,
                            PAL_U32 result,int ok)
{
    unsigned kind=0, v[9];
    if (target && pal_active_host && target==&pal_active_host->device) kind=1u;
    else if (target) kind=(target->surface.format==RG_FMT_INDEX1 ? 2u : 3u)
        + (huge_bits ? 2u : 0u);
    if (pal_point_calls[op][kind]!=0xffffu) ++pal_point_calls[op][kind];
    if (!ok && pal_point_failures[op][kind]!=0xffffu) ++pal_point_failures[op][kind];
    if (!pal_pixel_trace) return;
    if (ok) {
        if (pal_point_samples[op][kind]>=32u) return;
        ++pal_point_samples[op][kind];
    } else {
        if (pal_point_error_samples[op][kind]>=8u) return;
        ++pal_point_error_samples[op][kind];
    }
    v[0]=kind; v[1]=(unsigned)x; v[2]=(unsigned)y;
    v[3]=(unsigned)color; v[4]=(unsigned)(color>>16); v[5]=mode;
    v[6]=(unsigned)result; v[7]=(unsigned)(result>>16); v[8]=(unsigned)ok;
    pal_mask_words(op==2u ? "POINT SCAN" :
                   (op==1u ? "POINT WRITE" : "POINT READ"),v,9u);
}
#endif

/* Pixel @9: null DRAWMODE reads the physical color; nonnull writes
 * with ROP2 and returns 1, or 80000000h on error. */
static DWORD pal_win16_pixel_impl(LPVOID dest, short x, short y,
                       DWORD physical_color, LPVOID drawmode)
{
    RG_Device mem,*target=0;
    PAL_DDIBitmapStorage bits;
    rg_pixel result=0x80000000UL;
    unsigned rop2=0, huge_bits=0;
    int ok=0,screen=0;
    if (pal_win16_device(dest,&mem,&bits,&target)) {
        screen=target==&pal_active_host->device;
        if (!screen) huge_bits=target->surface.format==RG_FMT_INDEX4?
            bits.planar.increment!=0:bits.packed.map.segment_bytes!=0;
        if (drawmode) {
            if (!PAL_FAR_FITS(drawmode,2UL)) rop2=0xffffu;
            else {
                rop2=*(const WORD FAR *)drawmode;
                if (!rop2) rop2=0xffffu;
            }
        }
        if (screen) {
            pal_cursor_draw_hold();
            pal_cursor_exclude_bounds(target,x,y,(long)x+1L,(long)y+1L,0);
        }
        ok=rg_gdi_pixel(target,x,y,(rg_pixel)physical_color,rop2,&result);
        if (screen) pal_cursor_draw_end();
    }
#if defined(PAL_WIN31_BOOTTRACE)
    pal_point_trace(drawmode ? 1u : 0u,target,huge_bits,x,y,physical_color,rop2,result,ok);
#else
    (void)huge_bits; (void)ok;
#endif
    return (DWORD)result;
}
DWORD FAR PASCAL Pixel(LPVOID dest, short x, short y,
                       DWORD physical_color, LPVOID drawmode)
{
    DWORD result;
#if defined(PAL_WIN31_BOOTTRACE)
    int traced=pal_ddi_trace_enter("DDI Pixel ENTER");
    PAL_CURSOR_COUNT(pal_perf_pixel);
#endif
    result=pal_win16_pixel_impl(dest,x,y,physical_color,drawmode);
#if defined(PAL_WIN31_BOOTTRACE)
    if (traced) pal_boottrace_hex("DDI Pixel RETURN LO",(unsigned)result);
    if (traced) pal_boottrace_hex("DDI Pixel RETURN HI",(unsigned)(result>>16));
#endif
    return result;
}

/* RealizeObject @10: Win3.x DDK, GDI-owned physical storage. Pens and
 * solid/hollow/hatched brushes are private, WORD-aligned objects shared
 * with the common renderer. The DDK LOGBRUSH has a physical background
 * DWORD at byte 8 (unlike the SDK structure). No indirect allocations:
 * deletions are no-ops. Fonts remain GDI-realized; device bitmaps are off.
 */
/* Object realization needs a device format, not accessible pixel storage.
 * A size query can precede allocation of the bitmap's bits. Keep the
 * existing physical pen/brush representation for both screen and memory;
 * Output already converts physical indices for monochrome destinations. */
static RG_PixelFormat pal_win16_object_format(LPVOID dest)
{
    const PAL_BITMAP16 FAR *bitmap;
    PAL_U32 token;
    RG_PixelFormat display;
    if (!pal_active_host || !pal_active_host->running || !dest) return 0;
    display=pal_active_host->device.surface.format;
    token=pal_ddi_far_token((PAL_U16)FP_SEG(dest), (PAL_U16)FP_OFF(dest));
    if (token==pal_active_host->ddi.screen_token) return display;
    if (!PAL_FAR_FITS(dest,10UL)) return 0;
    bitmap=(const PAL_BITMAP16 FAR *)dest;
    if (bitmap->bmType!=0) return 0;
    return pal_ddi_memory_format(display,bitmap->bmPlanes,bitmap->bmBitsPixel);
}
static int pal_win16_object_target(LPVOID dest)
{
    return pal_win16_object_format(dest)!=0;
}
#if defined(PAL_WIN31_BOOTTRACE)
static void pal_trace_object_target(LPVOID dest)
{
    const PAL_BITMAP16 FAR *bitmap;
    PAL_U32 token;
    pal_boottrace_hex("DEST PRESENT", (unsigned)(dest != 0));
    if (!dest || !pal_active_host) return;
    token=pal_operand_token(dest);
    pal_boottrace_hex("DEST SCREEN", (unsigned)(token == pal_active_host->ddi.screen_token));
    if ((PAL_U32)(PAL_U16)FP_OFF(dest)+2UL > 65536UL) return;
    bitmap=(const PAL_BITMAP16 FAR *)dest;
    pal_boottrace_hex("DEST TYPE", (unsigned)bitmap->bmType);
    if (bitmap->bmType == 0 && (PAL_U32)(PAL_U16)FP_OFF(dest)+10UL <= 65536UL) {
        pal_boottrace_hex("DEST PLANES", bitmap->bmPlanes);
        pal_boottrace_hex("DEST BPP", bitmap->bmBitsPixel);
    }
}
#endif

#if defined(PAL_WIN31_BOOTTRACE)
static DWORD FAR PASCAL pal_trace_impl_RealizeObject(LPVOID dest, short style, LPVOID input,
                               LPVOID output, DWORD text_xform)
#else
DWORD FAR PASCAL RealizeObject(LPVOID dest, short style, LPVOID input,
                               LPVOID output, DWORD text_xform)
#endif
{
    const PAL_LogicalPen FAR *in_pen;
    const PAL_LogicalBrush FAR *in_brush;
    RG_Pen phys_pen;
    RG_Brush phys_brush;
    PAL_ObjectPolicy policy;
    const unsigned char *source;
    unsigned char FAR *target;
    unsigned i, size;
    if (!pal_object_layout_ok() || !pal_win16_object_target(dest)) return 0;
    if (style == -1 || style == -2) return 1; /* no owned resources */
    if (!input) return 0;
    source = 0;
    size = 0;
    if (!pal_win16_policy(&policy)) return 0;
    if (style == 1) { /* OBJ_PEN */
        PAL_LogicalPen logical;
        if (!PAL_FAR_FITS(input, sizeof(*in_pen))) return 0;
        in_pen = (const PAL_LogicalPen FAR *)input;
        logical=*in_pen;
        if (!pal_ddi_pen_realize(&policy,&logical,&phys_pen)) return 0;
        source = (const unsigned char *)&phys_pen;
        size = sizeof(phys_pen);
    } else if (style == 2) { /* OBJ_BRUSH */
        unsigned x_phase=0, y_phase=0;
        if (!PAL_FAR_FITS(input, sizeof(*in_brush))) return 0;
        in_brush = (const PAL_LogicalBrush FAR *)input;
        /* OBJ_BRUSH carries a POINT by value, not a far pointer.
         * Low word is x, high word is y; never load a selector here. */
        x_phase = (unsigned)(text_xform & 7UL);
        y_phase = (unsigned)((text_xform >> 16) & 7UL);
        if (in_brush->style==RG_BRUSH_PATTERN) {
            const PAL_BITMAP16 FAR *pb;
            const unsigned char FAR *raw;
            PAL_U32 bytes, addr, header_token;
            PAL_BITMAP16 header;
            PAL_DDIBitmapStorage storage;
            RG_Device memory,*tile;
            RG_PixelFormat format;
            if (!output) return (DWORD)sizeof(phys_brush);
            addr=in_brush->color; header_token=addr;
            if (!(addr>>16)) return 0;
            pb=(const PAL_BITMAP16 FAR *)MK_FP((unsigned)(addr>>16),(unsigned)(addr&65535UL));
            if (!PAL_FAR_FITS(pb,sizeof(*pb)) || IsBadHugeReadPtr((LPVOID)pb,sizeof(*pb))) return 0;
#if defined(PAL_WIN31_BOOTTRACE)
            if (pal_draw_trace) {
                unsigned v[6];
                v[0]=pal_draw_target(dest); v[1]=(unsigned)pb->bmType;
                v[2]=(unsigned)pb->bmWidth; v[3]=(unsigned)pb->bmHeight;
                v[4]=(unsigned)pb->bmWidthBytes;
                v[5]=((unsigned)pb->bmPlanes<<8)|pb->bmBitsPixel;
                pal_draw_record(6u,"DRAW TILE",v,6u);
            }
#endif
            header=*pb;
            format=pal_ddi_memory_format(policy.format,header.bmPlanes,header.bmBitsPixel);
            if (!format || header.bmType || header.bmWidth!=8 || header.bmHeight!=8 ||
                header.bmWidthBytes<=0) return 0;
            /* GDI's 8x8 brush BITMAP prefix need not contain meaningful
             * huge/plane-size metadata. The validated contiguous span is
             * sufficient; normalize the local header, never GDI's bytes. */
            header.bmWidthPlanes=(PAL_U32)(PAL_U16)header.bmWidthBytes*8UL;
            header.bmSegmentIndex=header.bmScanSegment=header.bmFillBytes=0;
            bytes=header.bmWidthPlanes*header.bmPlanes;
            addr=header.bmBits;
            if (!(addr>>16) || (addr&65535UL)+bytes>65536UL) return 0;
            raw=(const unsigned char FAR *)MK_FP((unsigned)(addr>>16),(unsigned)(addr&65535UL));
            if (IsBadHugeReadPtr((LPVOID)raw,bytes)) return 0;
            tile=pal_ddi_bind_target(&pal_active_host->device,
                pal_active_host->ddi.screen_token,header_token,&header,&memory,
                &storage,&pal_native_ddb_io,&pal_native_packed_ops);
            if (tile!=&memory ||
                !rg_brush_capture_pattern(tile,(8u-x_phase)&7u,(8u-y_phase)&7u,
                                           &phys_brush)) return 0;
        } else {
            PAL_LogicalBrush logical;
            logical=*in_brush;
            if (!pal_ddi_brush_realize(&policy,&logical,x_phase,y_phase,
                                       &phys_brush)) return 0;
        }
        source = (const unsigned char *)&phys_brush;
        size = sizeof(phys_brush);
    } else return 0; /* no fonts, device bitmaps or unknown styles */
    if (output) {
        if (!PAL_FAR_FITS(output, size)) return 0;
        target = (unsigned char FAR *)output;
        for (i=0; i<size; ++i) target[i]=source[i];
#if defined(PAL_WIN31_BOOTTRACE)
        if (pal_draw_trace) {
            unsigned v[8];
            PAL_U32 logical_color;
            v[0]=pal_draw_target(dest); v[1]=(unsigned)style;
            if (style==1) {
                in_pen=(const PAL_LogicalPen FAR *)input;
                logical_color=in_pen->color;
                v[2]=in_pen->style; v[3]=(unsigned)in_pen->width.x;
                v[6]=phys_pen.color; v[7]=phys_pen.style;
            } else {
                in_brush=(const PAL_LogicalBrush FAR *)input;
                logical_color=in_brush->color;
                v[2]=in_brush->style; v[3]=in_brush->hatch;
                v[6]=phys_brush.foreground; v[7]=phys_brush.style;
            }
            v[4]=(unsigned)logical_color; v[5]=(unsigned)(logical_color>>16);
            pal_draw_record(0u,"DRAW REALIZE",v,8u);
        }
#endif
    }
    return (DWORD)size;
}
#if defined(PAL_WIN31_BOOTTRACE)
DWORD FAR PASCAL RealizeObject(LPVOID dest, short style, LPVOID input,
                               LPVOID output, DWORD text_xform)
{
    DWORD result;
    int traced = pal_ddi_trace_enter("DDI RealizeObject ENTER");
    if (traced && pal_render_trace) pal_trace_object_target(dest);
    if (traced) pal_boottrace_hex("  style", (unsigned)style);
    if (traced) pal_boottrace_hex("  (input != 0)", (unsigned)(input != 0));
    if (traced) pal_boottrace_hex("  (output != 0)", (unsigned)(output != 0));
    if (traced && style == 2 && PAL_FAR_FITS(input, sizeof(PAL_LogicalBrush))) {
        const PAL_LogicalBrush FAR *b = (const PAL_LogicalBrush FAR *)input;
        pal_boottrace_hex("BRUSH ORIGIN X", (unsigned)text_xform);
        pal_boottrace_hex("BRUSH ORIGIN Y", (unsigned)(text_xform >> 16));
        pal_boottrace_hex("BRUSH STYLE", b->style);
        pal_boottrace_hex("BRUSH COLOR LO", (unsigned)b->color);
        pal_boottrace_hex("BRUSH COLOR HI", (unsigned)(b->color >> 16));
        pal_boottrace_hex("BRUSH HATCH", b->hatch);
        pal_boottrace_hex("BRUSH BACKGROUND LO", (unsigned)b->background);
        pal_boottrace_hex("BRUSH BACKGROUND HI", (unsigned)(b->background >> 16));
    }
    result = pal_trace_impl_RealizeObject(dest, style, input, output, text_xform);
    if (pal_draw_trace && !result && pal_win16_object_target(dest) &&
        ((style==1 && PAL_FAR_FITS(input,sizeof(PAL_LogicalPen))) ||
         (style==2 && PAL_FAR_FITS(input,sizeof(PAL_LogicalBrush))))) {
        unsigned v[8];
        PAL_U32 rgb;
        v[0]=pal_draw_target(dest); v[1]=(unsigned)style;
        if (style==1) {
            const PAL_LogicalPen FAR *p=(const PAL_LogicalPen FAR *)input;
            v[2]=p->style; v[3]=(unsigned)p->width.x; rgb=p->color;
        } else {
            const PAL_LogicalBrush FAR *b=(const PAL_LogicalBrush FAR *)input;
            v[2]=b->style; v[3]=b->hatch; rgb=b->color;
        }
        v[4]=(unsigned)rgb; v[5]=(unsigned)(rgb>>16);
        v[6]=v[7]=0xffffu;
        pal_draw_record(0u,"DRAW REALIZE",v,8u);
    }
    if (traced) pal_boottrace_hex("DDI RealizeObject RETURN LO", (unsigned)result);
    if (traced) pal_boottrace_hex("DDI RealizeObject RETURN HI", (unsigned)(result >> 16));
    return result;
}
#endif

/* Output @8: GDI's required OS_SCANLINES (4) and OS_POLYLINE (18),
 * the existing OS_RECTANGLE (6), plus harmless BEGIN/END scan hints.
 * Other shapes return -1 for GDI synthesis. Screen identity must be valid
 * before marshalling or touching the video memory. Scanline POINT[0].y
 * gives the common Y; POINT[1..count-1] each hold an (left,right) X pair.
 * Each polyline segment excludes its final endpoint, preventing double XOR
 * at joins. Bounds/ROP/physical objects are checked before drawing.
 */
static WORD pal_win16_output_impl(LPVOID dest, WORD style, WORD count,
                        LPVOID points, LPVOID pen, LPVOID brush,
                        LPVOID drawmode, LPVOID cliprect)
{
    const PAL_POINT16 FAR *pt;
    const PAL_Rect16 FAR *cr;
    const WORD FAR *draw;
    const unsigned char FAR *source;
    unsigned char *dst_bytes;
    PAL_ObjectPolicy policy;
    RG_Pen near_pen;
    RG_Brush near_brush;
    RG_Rect clipped;
    PAL_DDIBitmapStorage mbits;
    RG_Device mdevice, *target;
    const RG_Rect *cptr=0;
    unsigned i, rop2, bgmode;
    if (!pal_active_host || !pal_active_host->running || !dest)
        return (WORD)-1;
    if (!pal_win16_device(dest,&mdevice,&mbits,&target))
        return (WORD)-1;
    /* Hints draw no pixels; the wrapper manages screen cursor batching. */
    if (style == 80u || style == 81u) return 1u;
    if ((style != 4u && style != 6u && style != 18u) ||
        count < 2u || count > 16384u || !points || !drawmode ||
        !pal_object_layout_ok()) return (WORD)-1;
    if ((style == 6u && count != 2u) || !pal_win16_policy(&policy)) return (WORD)-1;
    /* Win16 far pointers have a 16-bit offset. Do not index a POINT
     * sequence across a 64 KiB segment wrap. */
    if ((PAL_U32)(PAL_U16)FP_OFF(points) +
        (PAL_U32)count * (PAL_U32)sizeof(PAL_POINT16) > 65536UL)
        return (WORD)-1;
    if (!PAL_FAR_FITS(drawmode, 4UL) ||
        (cliprect && !PAL_FAR_FITS(cliprect, sizeof(PAL_Rect16))) ||
        (pen && !PAL_FAR_FITS(pen, sizeof(near_pen))) ||
        (brush && !PAL_FAR_FITS(brush, sizeof(near_brush))))
        return (WORD)-1;
    pt = (const PAL_POINT16 FAR *)points;
    draw = (const WORD FAR *)drawmode;
    rop2 = draw[0]; bgmode = draw[1];
    if (rop2 < 1u || rop2 > 16u || bgmode < 1u || bgmode > 2u)
        return (WORD)-1;
    if (cliprect) {
        cr = (const PAL_Rect16 FAR *)cliprect;
        clipped.left = cr->left; clipped.top = cr->top;
        clipped.right = cr->right; clipped.bottom = cr->bottom;
        cptr = &clipped;
    }
    if (pen) {
        source = (const unsigned char FAR *)pen;
        dst_bytes = (unsigned char *)&near_pen;
        for (i=0; i<sizeof(near_pen); ++i) dst_bytes[i]=source[i];
        if (!rg_pen_valid_for_format(&near_pen,policy.format)) return (WORD)-1;
    }
    if (brush) {
        source = (const unsigned char FAR *)brush;
        dst_bytes = (unsigned char *)&near_brush;
        for (i=0; i<sizeof(near_brush); ++i) dst_bytes[i]=source[i];
        if (!rg_brush_valid(&near_brush) || near_brush.foreground>rg_pixel_ops_for_format(policy.format)->mask ||
            near_brush.background>rg_pixel_ops_for_format(policy.format)->mask) return (WORD)-1;
    }
#if defined(PAL_WIN31_BOOTTRACE)
    if (pal_draw_trace) {
        unsigned v[9];
        v[0]=pal_draw_target(dest); v[1]=style;
        v[2]=rop2; v[3]=bgmode;
        v[4]=pen?near_pen.style:0xffffu;
        v[5]=pen?near_pen.color:0xffffu;
        v[6]=brush?near_brush.style:0xffffu;
        v[7]=brush?near_brush.foreground:0xffffu;
        v[8]=brush?near_brush.background:0xffffu;
        pal_draw_record(1u,"DRAW OUTPUT",v,9u);
    }
#endif
    if (pen && !pal_ddi_pen_resolve(&policy,target->surface.format,&near_pen,&near_pen))
        return (WORD)-1;
    if (brush && !pal_win16_resolve_brush(&policy,&near_brush,target,drawmode))
        return (WORD)-1;
    return pal_ddi_output_resolved(target,style,count,pt,cptr,
        pen?&near_pen:0,brush?&near_brush:0,rop2,bgmode,
        target==pal_win16_cursor.screen?pal_cursor_exclude_bounds:0)
        ?1u:(WORD)-1;
}

#if defined(PAL_WIN31_BOOTTRACE)
static WORD FAR PASCAL pal_trace_impl_Output(LPVOID dest, WORD style, WORD count,
                        LPVOID points, LPVOID pen, LPVOID brush,
                        LPVOID drawmode, LPVOID cliprect)
#else
WORD FAR PASCAL Output(LPVOID dest, WORD style, WORD count,
                        LPVOID points, LPVOID pen, LPVOID brush,
                        LPVOID drawmode, LPVOID cliprect)
#endif
{
    WORD result;
    if (style==80u || style==81u) {
        result=pal_win16_output_impl(dest,style,count,points,pen,brush,
                                     drawmode,cliprect);
        if (style==81u) pal_cursor16_scan_end(&pal_win16_cursor);
        else if (pal_cursor_scan_batch && result==1u && pal_active_host && dest &&
                 pal_ddi_far_token((PAL_U16)FP_SEG(dest),
                   (PAL_U16)FP_OFF(dest))==pal_active_host->ddi.screen_token)
            pal_cursor16_scan_begin(&pal_win16_cursor);
        else pal_cursor16_scan_end(&pal_win16_cursor);
        return result;
    }
    /* Unrelated Output or a failed scan aborts a stale series. */
    if (style!=4u || !pal_active_host || !dest ||
        pal_ddi_far_token((PAL_U16)FP_SEG(dest),
          (PAL_U16)FP_OFF(dest))!=pal_active_host->ddi.screen_token)
        pal_cursor16_scan_end(&pal_win16_cursor);
    pal_cursor_draw_hold();
    result=pal_win16_output_impl(dest,style,count,points,pen,brush,
                                  drawmode,cliprect);
    if (result!=1u) pal_cursor16_scan_end(&pal_win16_cursor);
    pal_cursor_draw_end();
    return result;
}
#if defined(PAL_WIN31_BOOTTRACE)
WORD FAR PASCAL Output(LPVOID dest, WORD style, WORD count,
                        LPVOID points, LPVOID pen, LPVOID brush,
                        LPVOID drawmode, LPVOID cliprect)
{
    WORD result;
    int traced = pal_ddi_trace_enter("DDI Output ENTER");
    PAL_BITMAP16 mb;
    unsigned mask_op=0,mv[5];
    if (pal_mask_trace && style!=80u && style!=81u &&
        pal_mask_small(dest,&mb)) {
        mask_op=pal_mask_begin();
        if (mask_op) {
            mv[0]=mask_op; mv[1]=style; mv[2]=count;
            mv[3]=(unsigned)(pen!=0); mv[4]=(unsigned)(brush!=0);
            pal_mask_words("MASK OUTPUT",mv,5u);
            pal_mask_sample("MASK BEFORE",mask_op,&mb);
            if (mb.bmBitsPixel==1u && (style==4u || style==6u || style==18u))
                pal_mask_objects(mask_op,pen,brush,drawmode);
        }
    }
    switch (style) {
    case 4u: PAL_CURSOR_COUNT(pal_perf_scan); break;
    case 6u: PAL_CURSOR_COUNT(pal_perf_rect); break;
    case 18u: PAL_CURSOR_COUNT(pal_perf_poly); break;
    case 80u: case 81u: PAL_CURSOR_COUNT(pal_perf_hint); break;
    default: PAL_CURSOR_COUNT(pal_perf_other_output); break;
    }
    if (traced) {
        pal_boottrace_hex("  style", (unsigned)style);
        if (pal_hang_trace) pal_boottrace_hex("OUTPUT COUNT",(unsigned)count);
    }
    result = pal_trace_impl_Output(dest, style, count, points, pen, brush, drawmode, cliprect);
    if (pal_op_trace) pal_op_output(dest,style,count,points,pen,brush,drawmode,result);
    if (traced) pal_boottrace_hex("DDI Output RETURN LO", (unsigned)result);
    if (mask_op) {
        pal_mask_sample("MASK AFTER",mask_op,&mb);
        pal_mask_result(mask_op,result);
    }
    return result;
}
#endif

/* DDK GDI bootstrap and compatibility DDIs. These were missing in v0044
 * although our export validator reported all 19 *known* exports. GDI may
 * resolve the required ordinals before it ever calls Enable(style=1).
 * Keep this ABI complete independently of whether hardware starts.
 * Deliberately unsupported features return documented failures, never
 * pretend an operation drew anything or dereference an unknown PDEVICE.
 */
#if defined(PAL_WIN31_BOOTTRACE)
static WORD FAR PASCAL pal_trace_impl_Control(LPVOID device, WORD escape, LPVOID input,
                        LPVOID output)
#else
WORD FAR PASCAL Control(LPVOID device, WORD escape, LPVOID input,
                        LPVOID output)
#endif
{
    const WORD FAR *which=(const WORD FAR *)input;
    (void)device; (void)output;
    /* DDK QUERYESCSUPPORT (8); only this escape is implemented. */
    if (escape!=8u || !input ||
        (PAL_U32)(PAL_U16)FP_OFF(input)+2UL>65536UL) return 0;
    return *which==8u ? 1u : 0u;
}
#if defined(PAL_WIN31_BOOTTRACE)
WORD FAR PASCAL Control(LPVOID device, WORD escape, LPVOID input,
                        LPVOID output)
{
    WORD result;
    int traced = pal_ddi_trace_enter("DDI Control ENTER");
    if (traced) pal_boottrace_hex("  escape", (unsigned)escape);
    result = pal_trace_impl_Control(device, escape, input, output);
    if (traced) pal_boottrace_hex("DDI Control RETURN LO", (unsigned)result);
    return result;
}
#endif
#if defined(PAL_WIN31_BOOTTRACE)
static WORD FAR PASCAL pal_trace_impl_EnumDFonts(LPVOID device, LPVOID face,
                           FARPROC callback, LPVOID client)
#else
WORD FAR PASCAL EnumDFonts(LPVOID device, LPVOID face,
                           FARPROC callback, LPVOID client)
#endif
{
    (void)device; (void)face; (void)callback; (void)client;
    /* No DEVICE fonts; GDI owns its raster and TrueType fonts. */
    return 1u; /* documented no-device-fonts enumeration result */
}
#if defined(PAL_WIN31_BOOTTRACE)
WORD FAR PASCAL EnumDFonts(LPVOID device, LPVOID face,
                           FARPROC callback, LPVOID client)
{
    WORD result;
    int traced = pal_ddi_trace_enter("DDI EnumDFonts ENTER");
    result = pal_trace_impl_EnumDFonts(device, face, callback, client);
    if (traced) pal_boottrace_hex("DDI EnumDFonts RETURN LO", (unsigned)result);
    return result;
}
#endif
#if defined(PAL_WIN31_BOOTTRACE)
static WORD FAR PASCAL pal_trace_impl_EnumObj(LPVOID device, WORD style, FARPROC callback,
                        LPVOID client)
#else
WORD FAR PASCAL EnumObj(LPVOID device, WORD style, FARPROC callback,
                        LPVOID client)
#endif
{
    (void)device; (void)style; (void)callback; (void)client;
    /* No enumerated DEVICE pen/brush catalog yet; GDI stock objects
     * remain available through RealizeObject. Do not call a foreign thunk
     * with a guessed LOGPEN/LOGBRUSH wire layout. */
    return 1u; /* documented no-device-objects enumeration result */
}
#if defined(PAL_WIN31_BOOTTRACE)
WORD FAR PASCAL EnumObj(LPVOID device, WORD style, FARPROC callback,
                        LPVOID client)
{
    WORD result;
    int traced = pal_ddi_trace_enter("DDI EnumObj ENTER");
    result = pal_trace_impl_EnumObj(device, style, callback, client);
    if (traced) pal_boottrace_hex("DDI EnumObj RETURN LO", (unsigned)result);
    return result;
}
#endif
#if defined(PAL_WIN31_BOOTTRACE)
static WORD FAR PASCAL pal_trace_impl_GetCharWidth(LPVOID device, LPVOID buffer,
                             WORD first, WORD last, LPVOID font_address,
                             LPVOID drawmode, LPVOID text_transform)
#else
WORD FAR PASCAL GetCharWidth(LPVOID device, LPVOID buffer,
                             WORD first, WORD last, LPVOID font_address,
                             LPVOID drawmode, LPVOID text_transform)
#endif
{
    PAL_Win16FontBytes fb;
    PAL_Font16 font;
    RG_Glyph glyph;
    WORD FAR *out=(WORD FAR *)buffer;
    unsigned count,i;
    (void)device; (void)drawmode; (void)text_transform;
    if (!buffer || !font_address || first>last || last>255u ||
        (PAL_U32)(PAL_U16)FP_OFF(font_address)+
            (PAL_U32)PAL_FONT16_HEADER_BYTES>65536UL) return 0;
    count=(unsigned)(last-first)+1u;
    if ((PAL_U32)(PAL_U16)FP_OFF(buffer)+(PAL_U32)count*2UL>65536UL)
        return 0;
    fb.selector=(PAL_U16)FP_SEG(font_address);
    fb.base=(PAL_U16)FP_OFF(font_address);
    if (!pal_font16_open(&font,pal_win16_font_read,&fb,
                         65536UL-(PAL_U32)fb.base)) return 0;
    /* Validate full range first: no partial writes on a bad font. */
    for (i=0;i<count;++i)
        if (!pal_font16_glyph(&font,pal_win16_font_read,&fb,
                             (unsigned)first+i,&glyph)) return 0;
    for (i=0;i<count;++i) {
        (void)pal_font16_glyph(&font,pal_win16_font_read,&fb,
                              (unsigned)first+i,&glyph);
        out[i]=(WORD)glyph.width;
    }
    return 1u;
}
#if defined(PAL_WIN31_BOOTTRACE)
WORD FAR PASCAL GetCharWidth(LPVOID device, LPVOID buffer,
                             WORD first, WORD last, LPVOID font_address,
                             LPVOID drawmode, LPVOID text_transform)
{
    WORD result;
    int traced = pal_ddi_trace_enter("DDI GetCharWidth ENTER");
    result = pal_trace_impl_GetCharWidth(device, buffer, first, last, font_address, drawmode, text_transform);
    if (traced) pal_boottrace_hex("DDI GetCharWidth RETURN LO", (unsigned)result);
    return result;
}
#endif
#if defined(PAL_WIN31_BOOTTRACE)
static WORD FAR PASCAL pal_trace_impl_DeviceBitmap(LPVOID device, WORD command,
                             LPVOID bitmap, LPVOID data)
#else
WORD FAR PASCAL DeviceBitmap(LPVOID device, WORD command,
                             LPVOID bitmap, LPVOID data)
#endif
{
    (void)device; (void)command; (void)bitmap; (void)data;
    /* DDK-required stub. Never advertise RC_DEVBITS. */
    return 0u;
}
#if defined(PAL_WIN31_BOOTTRACE)
WORD FAR PASCAL DeviceBitmap(LPVOID device, WORD command,
                             LPVOID bitmap, LPVOID data)
{
    WORD result;
    int traced = pal_ddi_trace_enter("DDI DeviceBitmap ENTER");
    result = pal_trace_impl_DeviceBitmap(device, command, bitmap, data);
    if (traced) pal_boottrace_hex("DDI DeviceBitmap RETURN LO", (unsigned)result);
    return result;
}
#endif
/* FastBorder is present for historical ordinal compatibility but not yet
 * supported by our renderer. AX=0 requests GDI fallback (DDK); no pixels touched. */
#if defined(PAL_WIN31_BOOTTRACE)
static DWORD FAR PASCAL pal_trace_impl_FastBorder(LPVOID rect, WORD hx, WORD vy, DWORD rop,
                            LPVOID device, LPVOID brush, LPVOID mode,
                            LPVOID clip)
#else
DWORD FAR PASCAL FastBorder(LPVOID rect, WORD hx, WORD vy, DWORD rop,
                            LPVOID device, LPVOID brush, LPVOID mode,
                            LPVOID clip)
#endif
{
    (void)rect; (void)hx; (void)vy; (void)rop;
    (void)device; (void)brush; (void)mode; (void)clip;
    return 0UL;
}
#if defined(PAL_WIN31_BOOTTRACE)
DWORD FAR PASCAL FastBorder(LPVOID rect, WORD hx, WORD vy, DWORD rop,
                            LPVOID device, LPVOID brush, LPVOID mode,
                            LPVOID clip)
{
    DWORD result;
    int traced = pal_ddi_trace_enter("DDI FastBorder ENTER");
    PAL_CURSOR_COUNT(pal_perf_border);
    result = pal_trace_impl_FastBorder(rect, hx, vy, rop, device, brush, mode, clip);
    if (traced) pal_boottrace_hex("DDI FastBorder RETURN LO", (unsigned)result);
    if (traced) pal_boottrace_hex("DDI FastBorder RETURN HI", (unsigned)(result >> 16));
    return result;
}
#endif
#if defined(PAL_WIN31_BOOTTRACE)
static WORD FAR PASCAL pal_trace_impl_SetAttribute(LPVOID device, WORD a, WORD b, WORD c)
#else
WORD FAR PASCAL SetAttribute(LPVOID device, WORD a, WORD b, WORD c)
#endif
{
    (void)device; (void)a; (void)b; (void)c;
    /* Reserved function required by GDI: must return zero. */
    return 0u;
}
#if defined(PAL_WIN31_BOOTTRACE)
WORD FAR PASCAL SetAttribute(LPVOID device, WORD a, WORD b, WORD c)
{
    WORD result;
    int traced = pal_ddi_trace_enter("DDI SetAttribute ENTER");
    result = pal_trace_impl_SetAttribute(device, a, b, c);
    if (traced) pal_boottrace_hex("DDI SetAttribute RETURN LO", (unsigned)result);
    return result;
}
#endif

/* Select only mode policy here. GDIINFO publication is common to all
 * chipset targets, just like physical PDEVICE publication. */
static int pal_native_candidate(PAL_GDIINFO *candidate,unsigned *bios)
{
#ifdef PAL_WIN31_S3
    PAL_S3Profile profile;
    PAL_S3Route route=pal_s3_read_profile(&profile);
    if (route==PAL_S3_BLOCKED) {
        pal_boottrace("S3 CANDIDATE PROFILE BLOCKED");
        return 0;
    }
    if (!pal_s3_candidate(candidate,&profile)) return 0;
    *bios=S3TRIO_BIOS_640X480X8;
#else
    PAL_ET4KPlan plan;
    if (!pal_win16_et4k_profile_plan(&plan) ||
        !pal_et4k_plan_capability(candidate,&plan)) return 0;
    *bios=plan.bios_mode;
#endif
    return 1;
}

/* Windows 3.x DDI: style 1 requests GDIINFO, style 0 requests physical
 * initialization. The staging build always refuses style 0; separate
 * explicitly authorized trial builds may enter the native transaction. */
WORD FAR PASCAL Enable(LPVOID destination, WORD style,
                       LPSTR device_type, LPSTR output_file, LPVOID data)
{
    PAL_GDIINFO candidate;
    unsigned bios;
    unsigned char FAR *out;
    const unsigned char *in;
    unsigned i;
    (void)device_type; (void)output_file; (void)data;
    if (style == 0u) {
        int started;
        pal_boottrace("ENABLE0 ENTER");
        if (!pal_win16_install_ready()) return 0;
        started=pal_win16_activate(destination);
        pal_boottrace(started ? "ENABLE0 OK" : "ENABLE0 FAIL");
        pal_boottrace_hex("ENABLE0 RETURN", started ? 1u : 0u);
        return started ? 1u : 0u;
    }
    if (style != 1u || !destination) {
        pal_boottrace("ENABLE BAD STYLE OR NULL");
        return 0;
    }
    pal_boottrace("ENABLE1 ENTER");
    pal_advertised_bios=0;
    /* Never advertise 640x480 on an unknown or 256KiB card. Until we
     * have an authorized in-Windows capacity probe, require explicit
     * [Palettium] VRAMKiB in SYSTEM.INI. This is still just a candidate
     * GDIINFO; style=0 remains blocked. The planner caps stock-VDD
     * enhanced-mode candidates to a <=256KiB framebuffer. */
    if ((PAL_U32)(PAL_U16)FP_OFF(destination) +
        (PAL_U32)sizeof(candidate) > 65536UL ||
        !pal_native_candidate(&candidate,&bios)) {
        pal_boottrace("ENABLE1 FAIL");
        return 0;
    }
    out = (unsigned char FAR *)destination;
    in = (const unsigned char *)&candidate;
    for (i = 0; i < sizeof(candidate); ++i) out[i] = in[i];
    pal_boottrace_hex("GDIINFO SIZE", sizeof(candidate));
    pal_boottrace_hex("GDIINFO PDEVICE SIZE", candidate.dpDEVICEsize);
    pal_boottrace_hex("GDIINFO RASTER", candidate.dpRaster);
    pal_boottrace_hex("GDIINFO POLYGONALS", candidate.dpPolygonals);
    pal_boottrace_hex("GDIINFO TEXT", candidate.dpText);
    pal_boottrace_hex("GDIINFO PLANES", candidate.dpPlanes);
    pal_boottrace_hex("GDIINFO BITS", candidate.dpBitsPixel);
    pal_boottrace_hex("GDIINFO WIDTH", candidate.dpHorzRes);
    pal_boottrace_hex("GDIINFO HEIGHT", candidate.dpVertRes);
    pal_advertised_bios=bios;
    pal_boottrace("ENABLE1 OK");
    return (WORD)sizeof(candidate);
}

void FAR PASCAL Disable(LPVOID physical_device)
{
    PAL_U32 token;
    /* An unrelated PDEVICE may not remove a binding. The eventual
     * installed driver must also close its owning hardware session here.
     * No session is installed by PALSTAGE today. */
    if (!pal_active_host || !physical_device) return;
    token=pal_operand_token(physical_device);
    if (token != pal_active_host->ddi.screen_token) return;
#ifdef PAL_WIN31_NATIVE_REPAINT
    /* Stop callback dispatch before any logging or hardware teardown. */
    pal_repaint.armed=0;
    pal_user_repaint=0;
#endif
    pal_boottrace("DISABLE ENTER");
#ifdef PAL_WIN31_ENH_HOOK
    if (PAL_ENH_ACTIVE && PAL_ENH_RUNTIME!=0u &&
        pal_active_host == &pal_native_session.host) {
        unsigned status;
#if defined(PAL_WIN31_BOOTTRACE)
        pal_hook_sync();
        pal_hook_trace_live();
        pal_hook_live_enabled=0;
        pal_hook_recovery_enabled=0;
#endif
#ifdef PAL_WIN31_NATIVE_REPAINT
        pal_native_repaint_trace();
#endif
        pal_boottrace("HOOK REMOVE ENTER");
        status=pal_hook_remove();
        pal_boottrace_hex("HOOK REMOVE STATUS",status);
        pal_boottrace_hex("HOOK BACKGROUND",pal_hook_read(PAL_HOOK_BG));
        pal_boottrace_hex("HOOK FOREGROUND",pal_hook_read(PAL_HOOK_FG));
        pal_boottrace_hex("HOOK SAVE REGS",pal_hook_read(PAL_HOOK_SAVE));
        pal_boottrace_hex("HOOK RESTORE REGS",pal_hook_read(PAL_HOOK_RESTORE));
        pal_boottrace_hex("HOOK LAST FOCUS",pal_hook_read(PAL_HOOK_FOCUS));
        pal_boottrace_hex("HOOK QUERY COUNT",pal_hook_read(PAL_HOOK_QUERY));
        if (status!=1u) pal_boottrace("HOOK CONFLICT REBOOT REQUIRED");
    }
#endif
    pal_cursor_trace_snapshot(1);
    /* Detach the public binding before shutting the hardware down.
     * The static session and native selector context must remain valid
     * throughout RG_Hardware.close / BIOS restore. */
    pal_cursor16_unbind(&pal_win16_cursor);
    if (pal_active_host == &pal_native_session.host) {
        pal_active_host=0;
#ifdef PAL_WIN31_S3
        if (pal_native_session.vdd) {
            pal_boottrace("S3 FINAL LAYOUT");
            pal_s3_session_report_layout(&pal_native_session);
        }
        pal_s3_session_report(&pal_native_session);
        pal_s3_session_stop(&pal_native_session);
#else
        pal_screen_host_stop(&pal_native_session.host);
#endif
    } else {
        pal_active_host=0; /* staging test-host compatibility */
    }
}

/* ColorInfo @2: GDI passes a logical COLORREF (0x00BBGGRR) or an
 * explicit 0xFF00iiii palette index. Physical color is the framebuffer
 * index, NOT a DAC RGB value. Avoid dereferencing foreign PDEVICEs.
 */
#if defined(PAL_WIN31_BOOTTRACE)
static DWORD FAR PASCAL pal_trace_impl_ColorInfo(LPVOID device, DWORD color, LPVOID physical)
#else
DWORD FAR PASCAL ColorInfo(LPVOID device, DWORD color, LPVOID physical)
#endif
{
    PAL_ObjectPolicy policy;
    RG_PixelFormat format;
    rg_pixel logical,index=0;
    if ((physical && !PAL_FAR_FITS(physical,4UL)) ||
        !pal_win16_policy(&policy)) goto color_reject;
    format=pal_win16_object_format(device);
    if (!format || !pal_ddi_color_info(&policy,format,(PAL_U32)color,
                          physical!=0,&logical,&index)) goto color_reject;
    if (physical) *(DWORD FAR *)physical = (DWORD)index;
#if defined(PAL_WIN31_BOOTTRACE)
    if (pal_draw_trace) {
        unsigned v[7];
        v[0]=pal_draw_target(device); v[1]=(unsigned)(physical!=0);
        v[2]=(unsigned)color; v[3]=(unsigned)(color>>16);
        v[4]=(unsigned)logical; v[5]=(unsigned)(logical>>16);
        v[6]=physical?(unsigned)index:0xffffu;
        pal_draw_record(3u,"DRAW COLOR",v,7u);
    }
#endif
    return (DWORD)logical;
color_reject:
#if defined(PAL_WIN31_BOOTTRACE)
    if (pal_draw_trace) {
        unsigned v[7];
        v[0]=0xffffu; v[1]=(unsigned)(physical!=0);
        v[2]=(unsigned)color; v[3]=(unsigned)(color>>16);
        v[4]=v[5]=v[6]=0xffffu;
        pal_draw_record(3u,"DRAW COLOR",v,7u);
    }
#endif
    return 0;
}
#if defined(PAL_WIN31_BOOTTRACE)
DWORD FAR PASCAL ColorInfo(LPVOID device, DWORD color, LPVOID physical)
{
    DWORD result;
    int traced = 0;
    if (pal_hang_trace) {
        traced = pal_ddi_trace_enter("DDI ColorInfo ENTER");
    } else if (pal_render_trace && pal_color_trace_budget) {
        --pal_color_trace_budget;
        traced = pal_ddi_trace_enter("DDI ColorInfo ENTER");
    }
    if (traced) {
        if (pal_render_trace) pal_trace_object_target(device);
        pal_boottrace_hex("COLOR INPUT LO", (unsigned)color);
        pal_boottrace_hex("COLOR INPUT HI", (unsigned)(color >> 16));
        pal_boottrace_hex("COLOR FORWARD", (unsigned)(physical != 0));
    }
    result = pal_trace_impl_ColorInfo(device, color, physical);
    if (pal_save_trace && pal_save_serial && !physical &&
        pal_save_color_calls<32u) {
        unsigned sv[6];
        ++pal_save_color_calls;
        sv[0]=pal_save_serial; sv[1]=(unsigned)color;
        sv[2]=(unsigned)(color>>16); sv[3]=(unsigned)result;
        sv[4]=(unsigned)(result>>16); sv[5]=(unsigned)(device!=0);
        pal_mask_words("SAVE COLOR",sv,6u);
    }
    if (traced) pal_boottrace_hex("DDI ColorInfo RETURN LO", (unsigned)result);
    if (traced) pal_boottrace_hex("DDI ColorInfo RETURN HI", (unsigned)(result >> 16));
    return result;
}
#endif

/* ScanLR @12: read the underlying row without erasing the software
 * cursor. Hold composition during the search; DDBs need no hold. */
WORD FAR PASCAL ScanLR(LPVOID device, short x, short y,
                       DWORD physical, WORD style)
{
    RG_Device mem,*target=0;
    PAL_DDIBitmapStorage bits;
    int found=0,ok=0,screen=0;
    unsigned huge_bits=0;
    WORD result;
#if defined(PAL_WIN31_BOOTTRACE)
    int traced=pal_ddi_trace_enter("DDI ScanLR ENTER");
#endif
    if (pal_win16_device(device,&mem,&bits,&target)) {
        screen=target==&pal_active_host->device;
        if (!screen) huge_bits=target->surface.format==RG_FMT_INDEX4?
            bits.planar.increment!=0:bits.packed.map.segment_bytes!=0;
        if (screen) {
            pal_cursor_draw_hold();
            ok=rg_gdi_scanlr_cursor(target,x,y,(rg_pixel)physical,style,
                                    &pal_win16_cursor.image,&found);
            pal_cursor_draw_end();
        } else ok=rg_gdi_scanlr(target,x,y,(rg_pixel)physical,style,&found);
    }
    result=ok ? (WORD)found : 0x8000u;
#if defined(PAL_WIN31_BOOTTRACE)
    pal_point_trace(2u,target,huge_bits,x,y,physical,style,result,ok);
    if (traced) pal_boottrace_hex("DDI ScanLR RETURN LO",(unsigned)result);
#else
    (void)huge_bits;
#endif
    return result;
}

/* Win3.x palette DDIs have no PDEVICE argument; they are valid only
 * after the screen host has completed hardware and PDEVICE startup.
 * Keep Win16 far-memory copying here; core palette owns color policy.
 */
#if defined(PAL_WIN31_BOOTTRACE)
static void FAR PASCAL pal_trace_impl_SetPalette(short start, short count, LPVOID palette)
#else
void FAR PASCAL SetPalette(short start, short count, LPVOID palette)
#endif
{
    const unsigned char FAR *src = (const unsigned char FAR *)palette;
    PAL_ScreenHost *host = pal_active_host;
    RG_Color current;
    unsigned i, idx, off;
    if (!host || !host->running || host->device.surface.format!=RG_FMT_INDEX8 || !src || start < 0 || count < 0 ||
        (unsigned)start > 256u ||
        (unsigned)count > 256u-(unsigned)start ||
        !PAL_FAR_FITS(palette, 4UL*(unsigned)count)) return;
    /* Validate the entire transaction before any hardware write. */
    for (i=0; i<(unsigned)count; ++i) {
        idx = (unsigned)start+i;
        if (!rg_palette_is_static(idx)) continue;
        off = 4u*i;
        if (!rg_palette_get_entry(&host->palette, idx, &current) ||
            current.red != src[off] ||
            current.green != src[off+1u] ||
            current.blue != src[off+2u]) return;
    }
    for (i=0; i<(unsigned)count; ++i) {
        idx = (unsigned)start+i;
        if (rg_palette_is_static(idx)) continue;
        off = 4u*i;
        (void)pal_screen_host_palette(host, idx,
                src[off], src[off+1u], src[off+2u]);
    }
}
#if defined(PAL_WIN31_BOOTTRACE)
void FAR PASCAL SetPalette(short start, short count, LPVOID palette)
{
    int traced = pal_ddi_trace_enter("DDI SetPalette ENTER");
    if (traced) pal_boottrace_hex("  start", (unsigned)start);
    if (traced) pal_boottrace_hex("  count", (unsigned)count);
    pal_trace_impl_SetPalette(start, count, palette);
    if (traced) pal_boottrace("DDI SetPalette RETURN");
}
#endif

#if defined(PAL_WIN31_BOOTTRACE)
static void FAR PASCAL pal_trace_impl_GetPalette(short start, short count, LPVOID palette)
#else
void FAR PASCAL GetPalette(short start, short count, LPVOID palette)
#endif
{
    unsigned char FAR *dst = (unsigned char FAR *)palette;
    RG_Color color;
    unsigned i, off;
#if defined(PAL_WIN31_BOOTTRACE)
    unsigned nonblack=0, sv[6];
#endif
    if (!pal_active_host || !pal_active_host->running ||
        pal_active_host->device.surface.format!=RG_FMT_INDEX8 || !dst ||
        start < 0 || count < 0 || (unsigned)start > 256u ||
        (unsigned)count > 256u-(unsigned)start ||
        !PAL_FAR_FITS(palette, 4UL*(unsigned)count)) return;
    for (i=0; i<(unsigned)count; ++i) {
        if (!rg_palette_get_entry(&pal_active_host->palette,
                                   (unsigned)start+i, &color)) return;
        off = 4u*i;
        dst[off] = color.red;
        dst[off+1u] = color.green;
        dst[off+2u] = color.blue;
        dst[off+3u] = 0;
#if defined(PAL_WIN31_BOOTTRACE)
        if (color.red || color.green || color.blue) ++nonblack;
#endif
    }
#if defined(PAL_WIN31_BOOTTRACE)
    if (pal_save_trace && pal_save_palette_calls<48u) {
        ++pal_save_palette_calls;
        sv[0]=pal_save_serial; sv[1]=(unsigned)start;
        sv[2]=(unsigned)count; sv[3]=nonblack;
        pal_mask_words("SAVE PALETTE",sv,4u);
    }
#endif
}
#if defined(PAL_WIN31_BOOTTRACE)
void FAR PASCAL GetPalette(short start, short count, LPVOID palette)
{
    int traced = pal_ddi_trace_enter("DDI GetPalette ENTER");
    if (traced) pal_boottrace_hex("  start", (unsigned)start);
    if (traced) pal_boottrace_hex("  count", (unsigned)count);
    pal_trace_impl_GetPalette(start, count, palette);
    if (traced) pal_boottrace("DDI GetPalette RETURN");
}
#endif

#if defined(PAL_WIN31_BOOTTRACE)
static void FAR PASCAL pal_trace_impl_SetPalTrans(LPVOID translation)
#else
void FAR PASCAL SetPalTrans(LPVOID translation)
#endif
{
    const WORD FAR *src = (const WORD FAR *)translation;
    unsigned short table[256];
    unsigned i;
    if (!pal_active_host || !pal_active_host->running ||
        pal_active_host->device.surface.format!=RG_FMT_INDEX8) return;
    if (src && !PAL_FAR_FITS(translation, 512UL)) return;
    if (src) for (i=0; i<256u; ++i) table[i] = src[i];
    (void)rg_palette_set_translation(&pal_active_host->palette,
                                      src ? table : 0);
}
#if defined(PAL_WIN31_BOOTTRACE)
void FAR PASCAL SetPalTrans(LPVOID translation)
{
    int traced = pal_ddi_trace_enter("DDI SetPalTrans ENTER");
    pal_trace_impl_SetPalTrans(translation);
    if (traced) pal_boottrace("DDI SetPalTrans RETURN");
}
#endif

#if defined(PAL_WIN31_BOOTTRACE)
static void FAR PASCAL pal_trace_impl_GetPalTrans(LPVOID translation)
#else
void FAR PASCAL GetPalTrans(LPVOID translation)
#endif
{
    WORD FAR *dst = (WORD FAR *)translation;
    unsigned i, physical;
    if (!pal_active_host || !pal_active_host->running || !dst ||
        pal_active_host->device.surface.format!=RG_FMT_INDEX8) return;
    if (!PAL_FAR_FITS(translation, 512UL)) return;
    /* Validate the entire table before publishing any entry. */
    for (i=0; i<256u; ++i)
        if (!rg_palette_translate(&pal_active_host->palette, i, &physical))
            return;
    for (i=0; i<256u; ++i) {
        if (!rg_palette_translate(&pal_active_host->palette, i, &physical))
            return;
        dst[i] = (WORD)physical;
    }
}
#if defined(PAL_WIN31_BOOTTRACE)
void FAR PASCAL GetPalTrans(LPVOID translation)
{
    int traced = pal_ddi_trace_enter("DDI GetPalTrans ENTER");
    pal_trace_impl_GetPalTrans(translation);
    if (traced) pal_boottrace("DDI GetPalTrans RETURN");
}
#endif

/* UpdateColors @26: x/y/extents, followed by a 256-WORD physical-index
 * translation table. Bounds and all 256 values are validated by core
 * BEFORE the first pixel is touched.
 */
#if defined(PAL_WIN31_BOOTTRACE)
static void FAR PASCAL pal_trace_impl_UpdateColors(WORD x, WORD y, WORD width, WORD height,
                             LPVOID translation)
#else
void FAR PASCAL UpdateColors(WORD x, WORD y, WORD width, WORD height,
                             LPVOID translation)
#endif
{
    const WORD FAR *src = (const WORD FAR *)translation;
    unsigned short table[256];
    unsigned i;
    if (!pal_active_host || !pal_active_host->running || !src ||
        pal_active_host->device.surface.format!=RG_FMT_INDEX8) return;
    if (!PAL_FAR_FITS(translation, 512UL)) return;
    for (i=0; i<256u; ++i) table[i] = src[i];
    pal_cursor_draw_begin();
    (void)pal_screen_host_update_colors(pal_active_host, x, y,
                                        width, height, table);
    pal_cursor_draw_end();
}
#if defined(PAL_WIN31_BOOTTRACE)
void FAR PASCAL UpdateColors(WORD x, WORD y, WORD width, WORD height,
                             LPVOID translation)
{
    int traced = pal_ddi_trace_enter("DDI UpdateColors ENTER");
    pal_trace_impl_UpdateColors(x, y, width, height, translation);
    if (traced) pal_boottrace("DDI UpdateColors RETURN");
}
#endif
