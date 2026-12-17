#ifndef PAL_WIN31_VDD_FENCE_H
#define PAL_WIN31_VDD_FENCE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_entry.h"
#include "rg_video_producer.h"

/* Staged VMM primitives, NOT an exported guest API. All modifying
 * calls limited to the complete hooked A0..BF VGA aperture or a
 * port on the actual registered inventory. Native C caller verifies
 * actual handles, phase and exclusive serialized scope first. */
typedef struct PAL_VddCritState {
    unsigned long vm,claims,boosted;
} PAL_VddCritState;
unsigned long PAL_LIFE_CALL pal_vdd_sched_current(void);
unsigned long PAL_LIFE_CALL pal_vdd_sched_reentry(void);
unsigned long PAL_LIFE_CALL pal_vdd_sched_next(unsigned long vm);
void PAL_LIFE_CALL pal_vdd_sched_critical(PAL_VddCritState *);
int PAL_LIFE_CALL pal_vdd_os_close_v86(unsigned long vm);
int PAL_LIFE_CALL pal_vdd_os_v86_ptes(unsigned long vm,unsigned long *ptes);
void PAL_LIFE_CALL pal_vdd_os_trap_local(unsigned long vm,unsigned port);

/* Mandatory external proof, not a lock: all competing producers
 * (including raw PM aliases, IRQ producers, nested VM execution)
 * excluded for the entire transaction, live VMM roster stable,
 * resident nonblocking service context. No affirmative default.
 * Read-only and nonreentrant. VMM current/reentry observations
 * augment, but never establish, this proof. */
typedef int (*PAL_VddFenceScope)(void *,unsigned long current);
typedef struct PAL_Win31VddFence {
    const PAL_Win31VddControlContext *control;
    const RG_VideoVmRegistry *registry;
    const RG_VideoProducer *producer;
    PAL_VddFenceScope scope;
    void *scope_cookie;
} PAL_Win31VddFence;
typedef enum PAL_VddFenceResult {
    PAL_VDD_FENCE_INPUT=0,PAL_VDD_FENCE_DEFER,PAL_VDD_FENCE_SCOPE,
    PAL_VDD_FENCE_ROSTER,PAL_VDD_FENCE_MODIFY,PAL_VDD_FENCE_READBACK,
    PAL_VDD_FENCE_V86_CLOSED,PAL_VDD_FENCE_SYSTEM_A000,
    PAL_VDD_FENCE_OWNER_PAGE
} PAL_VddFenceResult;
typedef struct PAL_VddFenceReport {
    PAL_VddFenceResult result;
    unsigned long current,vm; /* controller and failing/last VM */
    unsigned long expected,attempted,modified,verified,trap_requests;
    unsigned page; /* failing PTE page, or zero */
    PAL_VddCritState critical; /* observation only, never authority */
    unsigned low_verified;
} PAL_VddFenceReport;

/* Explicit one-shot attempt; caller keeps display producers stopped
 * across failure and quarantines any partial changes. Does not
 * restore/enable access, retry, resume VMs or authorize hardware.
 * Sys_VM_Init route or later only. First check exact circular VMM roster versus stable registry, then
 * close each full hooked aperture and reassert local port trapping.
 * Recheck roster and fresh high-alias PTEs plus current low alias.
 * V86_CLOSED proves only the observed V86 mappings and trap REQUESTS,
 * not port bitmap readback, PM aliases, actual scheduler exclusion,
 * physical access or a complete RG_VideoMapOps.fence success.
 */
PAL_VddFenceResult pal_win31_vdd_fence_v86(const PAL_Win31VddFence *,
                                         PAL_VddFenceReport *);
/* Read-only fresh roster/PTE audit, not a fence or port/scheduler proof.
 * system_a000=0 requires all A0..BF pages denied; 1 requires the actual
 * system current, its high and low A0..AF mapped exactly to physical
 * A0..AF (P/U/W), all other aperture pages and VMs denied. No native
 * writes or port requests. Other values rejected. Report verified count
 * and first failing page/VM; vm=0 read concerns the current low alias. */
PAL_VddFenceResult pal_win31_vdd_audit_v86(const PAL_Win31VddFence *,
                                      unsigned system_a000,PAL_VddFenceReport *);
/* Normal owner-scoped VDD demand mapping. Only current exact physical
 * owner, fully registered aperture; all other VM pages denied. Other
 * pages of owner may be either denied or identity-mapped. Requires
 * actual board authority and the existing serialized scope, but NOT
 * a private PM selector or per-render lease. Do not combine with
 * v0255 experimental interval. An already-present target is refused
 * (unexpected fault). Late or partial failures are terminal to router.
 * Does not model guest state, release port traps or switch owners. */
int PAL_LIFE_CALL pal_vdd_os_map_owner_page(unsigned long,unsigned);
PAL_VddFenceResult pal_win31_vdd_owner_page(const PAL_Win31VddFence *,
                    const RG_VideoMap *,unsigned long vm,unsigned long page,
                    PAL_VddFenceReport *);
#endif
