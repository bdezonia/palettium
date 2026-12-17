#ifndef PAL_WIN31_VDD_INTERVAL_H
#define PAL_WIN31_VDD_INTERVAL_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_aperture.h"
#include "rg_video_transition.h"

/* Actual cooperative producer completion proof, not the client's token
 * by itself: all framebuffer/port/bank/cursor/engine work has finished,
 * hidden hardware state is accounted for, no retained live accesses,
 * and exclusive scope is held through revoke. No default. */
typedef int (*PAL_VddIntervalEndProof)(void *,RG_VideoVmRef,unsigned long);
typedef enum PAL_VddIntervalPhase {
    PAL_INTERVAL_EMPTY=0,PAL_INTERVAL_IDLE,PAL_INTERVAL_STARTING,
    PAL_INTERVAL_ACTIVE,PAL_INTERVAL_ENDING,PAL_INTERVAL_FAULT
} PAL_VddIntervalPhase;
typedef enum PAL_VddIntervalResult {
    PAL_INTERVAL_BAD=0,PAL_INTERVAL_DEFER,PAL_INTERVAL_OK,PAL_INTERVAL_FATAL
} PAL_VddIntervalResult;
typedef struct PAL_Win31VddInterval {
    PAL_Win31VddAperture *aperture;
    RG_VideoTransition *transition;
    PAL_VddApertureGrantProof grant;
    PAL_VddIntervalEndProof complete;
    void *cookie;
    PAL_VddIntervalPhase phase;
    unsigned long token;
    PAL_VddApertureResult aperture_result,contain_result;
    PAL_VddFenceReport audit;
} PAL_Win31VddInterval;

/* All operations from actual serialized resident platform callbacks.
 * No self-authentication or lock. Bind once to a fenced aperture and
 * drained transition; no separate producer/map association. */
int pal_win31_vdd_interval_bind(PAL_Win31VddInterval *,PAL_Win31VddAperture *,
      RG_VideoTransition *,PAL_VddApertureGrantProof,PAL_VddIntervalEndProof,void *);
/* Pure local state predicates; NOT native route proof. */
int pal_win31_vdd_interval_idle(const PAL_Win31VddInterval *);
int pal_win31_vdd_interval_active(const PAL_Win31VddInterval *);
int pal_win31_vdd_interval_closed(const PAL_Win31VddInterval *);
/* ENTER opens raw mapping then a single producer lease. Only success
 * writes output token/selector. LEAVE drains and releases the exact
 * completed producer, then revokes mapping before returning success.
 * No switch scheduling here: PM dispatcher schedules only after LEAVE.
 * BAD/DEFER preserve a known safe prior interval; FATAL must not return
 * normally. No timeout takeover, retries, or force-release. */
PAL_VddIntervalResult pal_win31_vdd_interval_enter(PAL_Win31VddInterval *,
                      unsigned long *,unsigned short *);
PAL_VddIntervalResult pal_win31_vdd_interval_leave(PAL_Win31VddInterval *,
                      unsigned long);
/* Terminal bookkeeping only; does not revoke or clear an active token. */
void pal_win31_vdd_interval_fault(PAL_Win31VddInterval *);
#endif
