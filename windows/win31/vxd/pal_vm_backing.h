#ifndef PAL_VM_BACKING_H
#define PAL_VM_BACKING_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_vm_storage.h"
#include "pal_vmm_alloc.h"
#include "pal_vm_events.h"

/* Win386 pre-ownership backing lifetime. Metadata is a caller-supplied
 * stable pool; capacity is a platform choice, never a shared VM limit.
 * Every image stays INVALID; no route, dispatcher, map or owner grant.
 * Production video transitions will require an actual map/owner policy,
 * not calls to this pre-ownership controller after publication. */
typedef struct PAL_Win31BackingVm {
    PAL_VgaVmStorage storage;
    PAL_Win31PageBlock pages;
    void *extra;                    /* optional independent board extension */
    PAL_ObserveStage stage;
    unsigned suspended;
} PAL_Win31BackingVm;

typedef enum PAL_Win31BackingResult {
    PAL_BACKING_OK=0, PAL_BACKING_INVALID, PAL_BACKING_MISSING,
    PAL_BACKING_NO_RECORD, PAL_BACKING_ALLOC_FAILED,
    PAL_BACKING_RELEASE_PENDING, PAL_BACKING_BUSY
} PAL_Win31BackingResult;

typedef struct PAL_Win31Backing {
    RG_VideoOwner owner;
    RG_VideoVmRegistry registry;
    PAL_Win31BackingVm *records;
    unsigned count;
    const PAL_VgaContextIo *binding;
    PAL_Win31PageServices services;
    unsigned long system_handle;
    unsigned init_complete,closing,exited;
    unsigned long created,initialized,stopped,destroyed,terminations;
    unsigned long acquired,freed,release_pending,missed,refused,alloc_failed;
    unsigned long unexpected_hardware;
} PAL_Win31Backing;

/* Metadata zero-initialized except distinct optional extra objects.
 * Call once before Device_Init. All messages and accesses serialized.
 * No implicit initialization of actual VGA hardware at any stage. */
int pal_win31_backing_init(PAL_Win31Backing *,PAL_Win31BackingVm *,unsigned,
                           const PAL_VgaContextIo *,const PAL_Win31PageServices *);
PAL_Win31BackingResult pal_win31_backing_control(PAL_Win31Backing *,
                                               unsigned long,unsigned long,unsigned long);
const PAL_Win31BackingVm *pal_win31_backing_find(const PAL_Win31Backing *,unsigned long);
/* Retry detached leases only, in noncritical serialized context.
 * Does not consult a native handle. Never retry at interrupt time. */
PAL_Win31BackingResult pal_win31_backing_retry(PAL_Win31Backing *);
/* Structural invariant for this pre-ownership phase, no hardware I/O.
 * Retained pending leases are allowed, but not registered/runnable. */
int pal_win31_backing_invariant(const PAL_Win31Backing *);
#endif
