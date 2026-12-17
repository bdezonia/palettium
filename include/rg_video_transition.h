#ifndef RG_VIDEO_TRANSITION_H
#define RG_VIDEO_TRANSITION_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_producer.h"

/* Serialized OS-neutral queue for VOLUNTARY display selection only.
 * Not an OS scheduler. Mandatory native stop/suspend/terminate
 * notifications are not queued here. One latest selection (including
 * explicit idle), exact generation, no pointer held across callbacks.
 * The platform proves prior routes safe during deferral and exclusive
 * execution scope during apply; all other producers independently
 * stopped. No implicit recovery, retry, resume or grant. */
typedef enum RG_VideoTransitionPhase {
    RG_TRANS_EMPTY=0,RG_TRANS_IDLE,RG_TRANS_DRAIN,RG_TRANS_READY,
    RG_TRANS_APPLYING,RG_TRANS_FAULT,RG_TRANS_CLOSED
} RG_VideoTransitionPhase;
typedef enum RG_VideoTransitionResult {
    RG_TRANS_INVALID=0,RG_TRANS_WAIT,RG_TRANS_PENDING,
    RG_TRANS_NONE,RG_TRANS_DONE,RG_TRANS_FAILED
} RG_VideoTransitionResult;
typedef struct RG_VideoTransition {
    RG_VideoMap *map;
    RG_VideoProducer *producer;
    RG_VideoVmRef target;
    unsigned has_target;
    RG_VideoTransitionPhase phase;
    RG_VideoMapResult map_result;
} RG_VideoTransition;
/* Bind once to the already initialized map and exact drained system producer. */
int rg_video_transition_bind(RG_VideoTransition *,RG_VideoMap *,RG_VideoProducer *);
/* Request replaces pending voluntary selection; never executes it.
 * Invalid ref leaves earlier queue intact. Drains immediately, but
 * an outstanding producer operation MUST be allowed to finish. */
RG_VideoTransitionResult rg_video_transition_request(RG_VideoTransition *,
                                                     const RG_VideoVmRef *);
/* Observe producer completion under serialized scope. IDLE does not
 * drain or reopen anything. PENDING is ready for a deferred event. */
RG_VideoTransitionResult rg_video_transition_poll(RG_VideoTransition *);
/* Mandatory post-map proof: actual full routing and scope remain
 * qualified, including PM access and nonparticipating producers.
 * Called even for a no-op map select. Apply always leaves the producer
 * drained, including selection of the system; OS-specific operation
 * admission separately opens its actual route and cooperative gate. */
typedef int (*RG_VideoTransitionRoutes)(void *,const RG_VideoVmRef *);
RG_VideoTransitionResult rg_video_transition_apply(RG_VideoTransition *,
                                           RG_VideoTransitionRoutes,void *);
/* Terminal quarantine, not map rollback. Platform prohibits normal
 * dispatch/resume on failure; does not forcibly clear active token. */
void rg_video_transition_fault(RG_VideoTransition *);
void rg_video_transition_close(RG_VideoTransition *);
#endif
