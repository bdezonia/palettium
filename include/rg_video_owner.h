#ifndef RG_VIDEO_OWNER_H
#define RG_VIDEO_OWNER_H
/* SPDX-License-Identifier: Apache-2.0 */
/* Exclusive physical video ownership, independent of renderer, chipset,
 * mode and OS. The adapter must serialize all calls, grant checks and
 * physical/virtual accesses (including interrupt/async producers).
 * This is a policy state machine, not a lock or hardware access guard.
 * Never copy or directly edit a live manager/context. */
typedef enum RG_VideoPhase {
    RG_VIDEO_UNINITIALIZED = 0,
    RG_VIDEO_IDLE,
    RG_VIDEO_OWNED,
    RG_VIDEO_SWITCHING,
    RG_VIDEO_FAULT
} RG_VideoPhase;

typedef enum RG_VideoResult {
    RG_VIDEO_OK = 0,
    RG_VIDEO_INVALID,
    RG_VIDEO_BUSY,
    RG_VIDEO_FAULTED,
    RG_VIDEO_NO_SNAPSHOT,
    RG_VIDEO_QUIESCE_FAILED,
    RG_VIDEO_CAPTURE_FAILED,
    RG_VIDEO_RESTORE_FAILED,
    RG_VIDEO_RESET_FAILED
} RG_VideoResult;

struct RG_VideoOwner;
typedef struct RG_VideoContext {
    struct RG_VideoOwner *owner;
    void *storage;                  /* caller-owned complete saved image */
    unsigned saved;                 /* valid only when not physically owned */
    unsigned long snapshot_serial;  /* changes when saved image is republished */
} RG_VideoContext;

/* All callbacks return nonzero on success. Invoked only with ordinary
 * clients revoked; no reentry or direct manager mutation. Each must
 * finish synchronously (including draining any pending producers).
 * quiesce: stop/drain all outgoing work, including cursor updates.
 * capture: write a complete restorable image (not just visible pixels).
 *          A failure may leave both hardware and storage inconsistent.
 * restore: read image without changing it; establish mapping/registers,
 *          palette, VRAM, caches, etc. and verify readiness for grant.
 *          Must not start asynchronous work before grant.
 * reset: optional; establish known quiet hardware after a fault, with
 *        cache invalidation. Does NOT reconstruct a lost snapshot. */
typedef struct RG_VideoOps {
    int (*quiesce)(void *hardware, void *storage);
    int (*capture)(void *hardware, void *storage);
    int (*restore)(void *hardware, const void *storage);
    int (*reset)(void *hardware);
} RG_VideoOps;

typedef struct RG_VideoOwner {
    RG_VideoOps ops;
    void *hardware;
    RG_VideoContext *current;
    RG_VideoPhase phase;
} RG_VideoOwner;

/* Zero-initialize both objects before first use. Owner init is one-time;
 * caller has already established quiet hardware with no active clients.
 * All attached contexts and storage must remain live until detached.
 * Storage must be independent for each context. A new context is invalid
 * until its adapter has prepared and explicitly marked a complete image. */
RG_VideoResult rg_video_owner_init(RG_VideoOwner *, const RG_VideoOps *, void *hardware);
RG_VideoResult rg_video_attach(RG_VideoOwner *, RG_VideoContext *, void *storage);
RG_VideoResult rg_video_detach(RG_VideoContext *);
RG_VideoResult rg_video_set_saved(RG_VideoContext *, int valid);

/* Check under adapter serialization for EACH operation; never cache a
 * positive result or treat it as permission after relinquishing a lock.
 * Virtual access refers only to private saved storage, never hardware. */
int rg_video_can_physical(const RG_VideoContext *);
int rg_video_can_virtual(const RG_VideoContext *);

/* Switch to a valid attached saved context, or NULL to release hardware.
 * Validate destination before revoking old owner. Same-owner and idle-to-
 * idle are no-ops. Once revoked, failures enter FAULT with no grant;
 * only already valid or successfully captured snapshots remain valid.
 * No auto-rollback.
 * Recover explicitly to idle with reset, then request a normal switch. */
RG_VideoResult rg_video_switch(RG_VideoOwner *, RG_VideoContext *next);
RG_VideoResult rg_video_recover(RG_VideoOwner *);

/* Initial capture only: caller owns an exclusively quiescent device
 * and all routes are fenced; no outgoing owner or previous publication.
 * Callback builds a complete independent target image. Does NOT
 * grant physical access. Must subsequently use a normal restore. */
typedef int (*RG_VideoInitialCapture)(void *,void *);
RG_VideoResult rg_video_capture_initial(RG_VideoOwner *,RG_VideoContext *,
                                        RG_VideoInitialCapture,void *);

#endif
