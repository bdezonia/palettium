#ifndef PAL_VGA_VM_STORAGE_H
#define PAL_VGA_VM_STORAGE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_alloc.h"
#include "rg_video_vm.h"
#include "vga_guest_vm.h"

typedef enum PAL_VgaVmStoragePhase {
    PAL_VGA_VM_STORAGE_EMPTY=0,
    PAL_VGA_VM_STORAGE_PENDING,
    PAL_VGA_VM_STORAGE_ATTACHED
} PAL_VgaVmStoragePhase;
typedef enum PAL_VgaVmStorageResult {
    PAL_VGA_VM_STORAGE_OK=0,
    PAL_VGA_VM_STORAGE_INVALID,
    PAL_VGA_VM_STORAGE_ALLOC_FAILED,
    PAL_VGA_VM_STORAGE_REGISTRY_REFUSED,
    PAL_VGA_VM_STORAGE_RELEASE_PENDING,
    PAL_VGA_VM_STORAGE_NOT_READY,
    PAL_VGA_VM_STORAGE_COPY_FAILED
} PAL_VgaVmStorageResult;

/* Stable, zero-initialized, caller-owned metadata; never copy live.
 * Extension storage is independently supplied per image by the board
 * adapter and stays alive through successful retirement. The registry
 * stores &image, NOT an opaque allocation token. All operations are
 * serialized with registry, map, dispatch and callbacks. */
typedef struct PAL_VgaVmStorage {
    PAL_VgaVmStoragePhase phase;
    RG_VideoStoreAllocator allocator;
    RG_VideoVmRegistry *registry;
    RG_VideoVm entry;
    RG_VideoContext slot;
    RG_VideoStore store;
    PAL_VgaContextImage image;
    PAL_VgaGuestVm guest;
    const PAL_VgaContextIo *binding;
    void *extra;
} PAL_VgaVmStorage;

/* Allocates exactly binding->capacity bytes and attaches INVALID.
 * If rollback cannot release, retain this record and retry retirement;
 * it is NOT registered and must not be reused. No hardware access. */
PAL_VgaVmStorageResult pal_vga_vm_storage_create(PAL_VgaVmStorage *,
    RG_VideoVmRegistry *,const PAL_VgaContextIo *,void *,
    const RG_VideoStoreAllocator *,unsigned long,int);
/* Board-specific pure private extension copy. A successful callback
 * checks source extension validity for this binding and copies it.
 * No hardware, allocation, callbacks into the registry or side effects
 * outside destination extension. Base VGA uses NULL. */
typedef int (*PAL_VgaSeedExtra)(const PAL_VgaContextIo *,void *,const void *);

/* Seed an INVALID creating record, without publishing it. Source must
 * be a complete, qualified, immutable private template for this exact
 * device binding, NOT a registered image (use seed_from_vm for that).
 * Both stores, metadata, extra objects and transfer buffer must be
 * mutually disjoint; distinct wrappers alone cannot prove independence.
 * Caller serializes/fences all producers, holds source fixed, supplies
 * buffer of 2..65535 bytes and chooses appropriate initial video state.
 * Full backing is copied then reread and compared after all writes.
 * Failure leaves dest unpublished/invalid; partial bytes are disposable,
 * full retry allowed. Success still requires publish, ready and mapping.
 * Neither function creates timing values or samples real hardware. */
PAL_VgaVmStorageResult pal_vga_vm_storage_seed_from_template(
    PAL_VgaVmStorage *,RG_VideoVmRef,const PAL_VgaContextImage *,
    PAL_VgaSeedExtra,rg_u8 *,unsigned);
/* Same contract; source must be a live, saved, nonphysical RUNNABLE
 * or SUSPENDED record of the same registry with exact generation.
 * Explicit caller policy must approve copying its video contents. */
PAL_VgaVmStorageResult pal_vga_vm_storage_seed_from_vm(
    PAL_VgaVmStorage *,RG_VideoVmRef,const PAL_VgaVmStorage *,RG_VideoVmRef,
    PAL_VgaSeedExtra,rg_u8 *,unsigned);

/* Only initial publication, after caller-qualified complete private
 * image construction. Structural checks cannot prove capture fidelity
 * or board extension qualification. Does NOT mark runnable or grant
 * physical ownership. The map/registry manages later transitions. */
PAL_VgaVmStorageResult pal_vga_vm_storage_publish(PAL_VgaVmStorage *,RG_VideoVmRef);
/* Caller has stopped through appropriate registry/map path, revoked
 * all mappings/routes, canceled callbacks, and discarded dispatch
 * (including the embedded guest). Only a matching stopped generation
 * can detach. Detach BEFORE release; never free on registry refusal. */
PAL_VgaVmStorageResult pal_vga_vm_storage_destroy(PAL_VgaVmStorage *,RG_VideoVmRef);
/* For detached resources only, not associated with a native handle.
 * Keep entire metadata and provider alive until this succeeds. */
PAL_VgaVmStorageResult pal_vga_vm_storage_retry(PAL_VgaVmStorage *);
#endif
