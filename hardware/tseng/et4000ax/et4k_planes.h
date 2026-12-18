#ifndef PAL_ET4K_PLANES_H
#define PAL_ET4K_PLANES_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_planes.h"

/* ET4000AX-specific adapter for the common four-plane context engine.
 * Caller confirms actual installed capacity, ET4000AX identity, KEY
 * enabled, exclusive access and IBM-compatible segmented addressing.
 * Rejects CR36 linear/TLI addressing; does not change CR36 or unlock.
 * No renderer cache access: caller invalidates any cached banking.
 * Same strict preconditions and failure rules as VGA plane engine.
 * Native qualification pending; not a driver/VDD integration. */
int et4k_capture_planes(const PAL_VgaPlaneIo *, rg_offset capacity,
                        int key_confirmed, const RG_VideoStore *,
                        rg_u8 *, unsigned, const PAL_VgaLatchScratch *,
                        PAL_VgaLatchImage *);
int et4k_restore_planes(const PAL_VgaPlaneIo *, rg_offset capacity,
                        int key_confirmed, const RG_VideoStore *,
                        rg_u8 *, unsigned, rg_offset, const PAL_VgaLatchImage *);

/* Live snapshot uses already established KEY; never reacquire KEY
 * or normalize hidden phases during a guest byte operation. */
int et4k_snapshot_latches(const PAL_VgaPlaneIo *,rg_offset capacity,
                        int key_confirmed,rg_u8 observed_bank,
                        const PAL_VgaLatchScratch *,PAL_VgaLatchImage *);

#endif
