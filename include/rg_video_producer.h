#ifndef RG_VIDEO_PRODUCER_H
#define RG_VIDEO_PRODUCER_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_map.h"

/* One cooperating system-display producer (e.g. Win16 DRV). A lease
 * spans a whole hardware operation, not individual bus accesses.
 * This is an OS-neutral admission/drain contract, NOT a mutex, CPU
 * exclusion, a selector revocation or authorization to map hardware.
 * Platform serializes all calls with map/registry/owner and validates
 * the real producer identity; raw aliases and nonparticipants require
 * independent exclusion. No pointer/token is sent to arbitrary guests.
 */
typedef enum RG_VideoProducerPhase {
    RG_PRODUCER_EMPTY=0, RG_PRODUCER_DRAINED, RG_PRODUCER_OPEN,
    RG_PRODUCER_DRAINING, RG_PRODUCER_FAULT
} RG_VideoProducerPhase;
typedef struct RG_VideoProducer {
    const RG_VideoVmRegistry *registry;
    const RG_VideoMap *map;
    RG_VideoVmRef system;
    unsigned long last_token,active;
    RG_VideoProducerPhase phase;
} RG_VideoProducer;

/* Bind once to the exact system generation (even while creating).
 * Starts drained; suitable for first-system bootstrap. */
int rg_video_producer_bind(RG_VideoProducer *,const RG_VideoVmRegistry *);
int rg_video_producer_drained(const RG_VideoProducer *,const RG_VideoVmRegistry *);
/* Reopen only after a verified system physical grant. Caller separately
 * qualifies actual PM access/routing and hidden-state tracking. */
int rg_video_producer_open(RG_VideoProducer *,const RG_VideoMap *);
/* Exactly one outstanding lease, no implicit nesting. On refusal
 * leaves *token unchanged. Tokens never repeat in a session. */
int rg_video_producer_enter(RG_VideoProducer *,unsigned long *token);
int rg_video_producer_active(const RG_VideoProducer *,unsigned long token);
/* Close admission immediately. Zero can mean a real outstanding
 * operation: let that operation finish, then schedule the transition.
 * Never wait/spin or forcibly release the active producer. */
int rg_video_producer_drain(RG_VideoProducer *);
int rg_video_producer_leave(RG_VideoProducer *,unsigned long token);
/* Terminal quarantine; never grants or reopens. */
void rg_video_producer_fault(RG_VideoProducer *);
#endif
