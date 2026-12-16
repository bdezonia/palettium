#ifndef RG_VIDEO_VM_H
#define RG_VIDEO_VM_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_owner.h"

/* OS-neutral VM lifetime/handle association. One registry per exclusive
 * video owner. The platform serializes all notifications, dispatch,
 * mapping/trap changes and owner calls (including interrupt producers).
 * No allocator, hardware access, scheduler or native ABI here.
 * All entries and storage remain stable until destroy succeeds. */
typedef struct RG_VideoVmRef {
    unsigned long handle;           /* opaque nonzero 32-bit platform key */
    unsigned long generation;       /* never recycled within registry */
} RG_VideoVmRef;

typedef enum RG_VideoVmState {
    RG_VM_EMPTY=0, RG_VM_CREATING, RG_VM_RUNNABLE,
    RG_VM_SUSPENDED, RG_VM_STOPPED
} RG_VideoVmState;

typedef struct RG_VideoVm {
    struct RG_VideoVm *next;
    RG_VideoVmRef ref;
    RG_VideoContext *slot;
    RG_VideoVmState state;
} RG_VideoVm;

typedef struct RG_VideoVmRegistry {
    RG_VideoOwner *owner;
    RG_VideoVm *head;
    RG_VideoVm *system;
    unsigned long last_generation;
} RG_VideoVmRegistry;

/* Zero-init registry, entries, slots before first use. Registry must be
 * the only policy client of owner (board services may invalidate images).
 * Owner must be initialized idle. System entry precedes guest entries.
 * Create attaches an INVALID image; publish after preparing storage.
 * Generation exhaustion refuses new creation rather than wrapping. */
RG_VideoResult rg_video_vm_init(RG_VideoVmRegistry *,RG_VideoOwner *);
RG_VideoResult rg_video_vm_create(RG_VideoVmRegistry *,RG_VideoVm *,
                  RG_VideoContext *,void *storage,unsigned long handle,int system);

/* Resolve native handle at event delivery; copy ref for deferred work.
 * Lookups do not grant access; never cache entry pointers across unlock.
 * Each queued ref must be discarded at registry teardown. */
const RG_VideoVm *rg_video_vm_find(const RG_VideoVmRegistry *,unsigned long);
const RG_VideoVm *rg_video_vm_resolve(const RG_VideoVmRegistry *,RG_VideoVmRef);

/* Platform attests saved storage complete; no publication after stop.
 * Ready/resume require saved snapshot, not an implicit hardware grant. */
RG_VideoResult rg_video_vm_publish(RG_VideoVmRegistry *,RG_VideoVmRef,int valid);
RG_VideoResult rg_video_vm_ready(RG_VideoVmRegistry *,RG_VideoVmRef);
RG_VideoResult rg_video_vm_resume(RG_VideoVmRegistry *,RG_VideoVmRef);

/* Only first creating system entry, sole registry record, no prior
 * snapshot publication or physical ownership. No reset/retry against
 * a later live system. Platform calls through the bootstrap map gate
 * with explicit authority, not through ordinary VM creation. */
int rg_video_vm_bootstrap_eligible(const RG_VideoVmRegistry *,RG_VideoVmRef);
RG_VideoResult rg_video_vm_capture_initial(RG_VideoVmRegistry *,RG_VideoVmRef,
                                          RG_VideoInitialCapture,void *);

/* Explicit display ownership request, independent from keyboard focus;
 * NULL releases owner. Platform must fence real port/memory access and
 * keep guests unscheduled during transitions until OS mapping coherent.
 * The registry gates logical grants only. */
RG_VideoResult rg_video_vm_select(RG_VideoVmRegistry *,const RG_VideoVmRef *);

/* Suspend/stop revoke execution eligibility and release a current
 * physical grant synchronously; failure is reported but state remains
 * suspended/stopped after capture/quiesce fault. Stop may follow partial
 * creation; final saved image retained for read-only presentation.
 * Destroy is separate, requires stopped state, no current owner, caller
 * has unbound dispatch, canceled queued callbacks, and revoked mappings.
 * System destroyed only after all guests. Never free on failed destroy. */
RG_VideoResult rg_video_vm_suspend(RG_VideoVmRegistry *,RG_VideoVmRef);
RG_VideoResult rg_video_vm_stop(RG_VideoVmRegistry *,RG_VideoVmRef);
RG_VideoResult rg_video_vm_destroy(RG_VideoVmRegistry *,RG_VideoVmRef);

/* Fresh gates for each operation under serialization. Snapshot viewing
 * is read-only, does NOT emulate guest reads (which change latches).
 * Caller must dispatch only through these gates, never via cached slot. */
RG_VideoContext *rg_video_vm_guest(const RG_VideoVmRegistry *,RG_VideoVmRef);
RG_VideoContext *rg_video_vm_physical(const RG_VideoVmRegistry *,RG_VideoVmRef);
const RG_VideoContext *rg_video_vm_view(const RG_VideoVmRegistry *,RG_VideoVmRef);
#endif
