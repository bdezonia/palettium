#ifndef PAL_VMM_GUEST_H
#define PAL_VMM_GUEST_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_map.h"
#include "vga_guest_vm.h"

/* Caller-owned association, valid only for the exact registry ref
 * lifetime. Lookup is a pure, synchronous association lookup, not a
 * scheduler or permission callback; no allocation, reentry, mutation
 * or I/O. Entries and dispatchers live through the serialized call.
 * Returned ref, slot, owner and storage identity must all match. */
typedef struct PAL_Win31GuestBinding {
    RG_VideoVmRef ref;
    PAL_VgaGuestVm *guest;
} PAL_Win31GuestBinding;
typedef const PAL_Win31GuestBinding *(*PAL_Win31GuestLookup)(void *,RG_VideoVmRef);

/* Resolve a current synchronous handle and verify the exact binding
 * under mapping/registry serialization. No physical access. */
PAL_VgaGuestVm *pal_win31_guest_binding(const RG_VideoMap *,
                      PAL_Win31GuestLookup,void *,RG_VideoVmRef);
#endif
