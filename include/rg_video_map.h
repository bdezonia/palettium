#ifndef RG_VIDEO_MAP_H
#define RG_VIDEO_MAP_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_vm.h"

/* Platform-facing transaction gate. Caller has already stopped all
 * guest execution and serialized all display producers before entry;
 * keep them stopped on ANY fault. Neither callback may reenter.
 * fence: verify removal of all guest direct aperture/port access.
 * arm: verify coherent trapped routes for ALL VMs, with selected
 * logical physical owner (NULL if none). Do NOT enable raw mappings
 * or untrapped ports, start producers, or resume guests here.
 * On failure either callback may have partially modified OS mappings.
 * No rollback is assumed; explicit recovery must fence again. */
typedef struct RG_VideoMapOps {
    int (*fence)(void *);
    int (*arm)(void *,const RG_VideoVmRef *);
} RG_VideoMapOps;

typedef enum RG_VideoMapPhase {
    RG_MAP_UNINITIALIZED=0, RG_MAP_BUSY, RG_MAP_READY, RG_MAP_FAULT
} RG_VideoMapPhase;
typedef enum RG_VideoMapResult {
    RG_MAP_OK=0, RG_MAP_INVALID, RG_MAP_IN_PROGRESS, RG_MAP_FAULTED,
    RG_MAP_FENCE_FAILED, RG_MAP_OWNER_FAILED, RG_MAP_ARM_FAILED,
    RG_MAP_AUTHORITY_REFUSED
} RG_VideoMapResult;
typedef struct RG_VideoMap {
    RG_VideoVmRegistry *registry;
    RG_VideoMapOps ops;
    void *cookie;
    RG_VideoMapPhase phase;
    RG_VideoResult last_owner_result;
    RG_VideoVmRef pending_ref;      /* lifecycle request not yet delivered */
    unsigned pending_halt;          /* 0 none, 1 suspend, 2 stop */
} RG_VideoMap;

/* Zero-init once, owner idle; init fences/arms even with no owner.
 * While attached, use this coordinator for select/suspend/stop and
 * recovery. Create/publish/ready/resume/destroy remain registry calls
 * only under serialization with routes independently fenced on create/
 * destroy; never change physical owner directly. Resume guest execution
 * only when READY and the platform has verified its scheduling policy.
 * A failed preflight leaves previous phase and mappings unchanged. */
RG_VideoMapResult rg_video_map_init(RG_VideoMap *,RG_VideoVmRegistry *,
                                   const RG_VideoMapOps *,void *);
/* Explicit INITIAL system-ownership transaction (alternative to init).
 * Platform has acquired exclusive hardware authority and stopped all
 * clients/producers; authorize verifies that authority, exact system
 * identity, and permissible initial-state normalization. It is a pure
 * policy check, invoked BEFORE any fence or hardware access. No second
 * VDD may use this to seize an existing display. The proof stays true
 * throughout the serialized transaction and any explicit recovery.
 * Capture builds an independent complete private image with routes
 * fenced; then publish readiness, normal verified restore and arm
 * selected-system trapped routes. No scheduler resume. Any post-fence
 * failure uses usual fault/quarantine; no automatic grant/retry.
 * Authority refusal leaves map uninitialized and no routes touched. */
typedef struct RG_VideoBootOps {
    int (*authorize)(void *,RG_VideoVmRef);
    RG_VideoInitialCapture capture;
} RG_VideoBootOps;
RG_VideoMapResult rg_video_map_bootstrap(RG_VideoMap *,RG_VideoVmRegistry *,
    const RG_VideoMapOps *,void *,RG_VideoVmRef,const RG_VideoBootOps *,void *);
RG_VideoMapResult rg_video_map_select(RG_VideoMap *,const RG_VideoVmRef *);
RG_VideoMapResult rg_video_map_suspend(RG_VideoMap *,RG_VideoVmRef);
RG_VideoMapResult rg_video_map_stop(RG_VideoMap *,RG_VideoVmRef);
/* Explicit recovery: fence first; release logical owner or reset
 * owner fault; deliver any pending suspend/stop after re-fence, then
 * arm trapped idle policy. No automatic regrant. */
RG_VideoMapResult rg_video_map_recover(RG_VideoMap *);
/* Latch logical route failure after an attempted external event.
 * No hardware/registry/VM mutation, callbacks, implicit fencing or
 * recovery. Caller owns serialized resident fault bookkeeping
 * and MUST prevent execution until an explicit recovery fence. */
void rg_video_map_quarantine(RG_VideoMap *);
int rg_video_map_ready(const RG_VideoMap *);
RG_VideoContext *rg_video_map_guest(const RG_VideoMap *,RG_VideoVmRef);
RG_VideoContext *rg_video_map_physical(const RG_VideoMap *,RG_VideoVmRef);
#endif
