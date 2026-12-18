#ifndef PAL_WIN31_VDD_SWITCH_H
#define PAL_WIN31_VDD_SWITCH_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_fence.h"
#include "rg_video_transition.h"

/* Fixed VMM global event callback, not a guest API. EDX is a fresh
 * 32-bit ticket, never a pointer/VM handle. ESI result is native
 * event handle; zero is refusal. Only cancel an outstanding handle. */
unsigned long PAL_LIFE_CALL pal_vdd_os_schedule_switch(unsigned long ticket);
void PAL_LIFE_CALL pal_vdd_os_cancel_switch(unsigned long handle);
typedef enum PAL_VddSwitchOrigin {
    PAL_SWITCH_FOCUS=1,PAL_SWITCH_EVENT,PAL_SWITCH_CLOSE
} PAL_VddSwitchOrigin;
/* Actual selected DDB and callback provenance, serialized resident
 * nonblocking domain. FOCUS must certify previous routes
 * remain safe until the event. EVENT must certify full exclusive transition scope, all
 * nonparticipants fenced, no blocking/nested callbacks during map
 * operations. CLOSE certifies scheduler bookkeeping and teardown.
 * Event bookkeeping is separately serialized by the trusted VMM
 * callback/notification paths (no IRQ caller); it must
 * consume the delivered handle even if board-scope proof fails.
 * Pure, true for entire call; no default. Native current/reentry
 * observations are consistency checks, NOT a lock. */
typedef int (*PAL_VddSwitchScope)(void *,PAL_VddSwitchOrigin,unsigned long,
                                  const PAL_VddControlFrame *);
typedef struct PAL_Win31VddSwitch {
    const PAL_Win31VddControlContext *control;
    RG_VideoTransition *transition;
    PAL_VddSwitchScope scope;
    RG_VideoTransitionRoutes routes;
    void *cookie;
    unsigned long ticket,handle,event_vm;
    unsigned busy,closed,failed;
} PAL_Win31VddSwitch;
/* Zero-init bookkeeping, immutable association configured by actual
 * platform router. Not the actual DDB route. Focus target can be a
 * different VM from current; never treat keyboard focus as VDD focus. */
typedef enum PAL_VddSwitchResult {
    PAL_SWITCH_IGNORED=0,PAL_SWITCH_ACCEPTED=1,PAL_SWITCH_FATAL=2
} PAL_VddSwitchResult;
PAL_VddSwitchResult pal_win31_vdd_switch_focus(PAL_Win31VddSwitch *,
                                               const PAL_VddControlFrame *);
/* VMM callback, 1=normal including stale ticket, 0=must not return
 * normally (bring-up fatal path). No event rescheduling on failure. */
int pal_win31_vdd_switch_event(PAL_Win31VddSwitch *,unsigned long vm,
                               unsigned long ticket);
/* Qualified teardown only; cancel live handle once. Never cancel a
 * consumed event, clear outstanding lease, or restore hardware. */
/* Cancel only an exact queued lifetime before mandatory halt.
 * Caller holds actual lifecycle scope and drained producer. */ 
int pal_win31_vdd_switch_forget(PAL_Win31VddSwitch *,RG_VideoVmRef);
int pal_win31_vdd_switch_close(PAL_Win31VddSwitch *);
/* Stable resident instance owned by pal_vdd_selected_native.c.
 * Its configuration still requires the real selected platform. */
extern PAL_Win31VddSwitch pal_vdd_switch_context;
int PAL_LIFE_CALL pal_vdd_switch_event_native(unsigned long,unsigned long);
#endif
