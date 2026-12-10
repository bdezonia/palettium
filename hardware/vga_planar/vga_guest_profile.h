#ifndef PAL_VGA_GUEST_PROFILE_H
#define PAL_VGA_GUEST_PROFILE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_guest_ports.h"
#include "vga_timing.h"

/* Independent capabilities, not inferred from a chipset name.
 * The named 86Box profiles below represent only tested v0216/v0221
 * configurations. No universal hardware defaults or probe. */
typedef struct PAL_VgaGuestProfile {
    rg_offset capacity;
    PAL_VgaDacCommit dac_commit;
    PAL_VgaStatusBit7 status7;
    PAL_VgaLocationLayout chain_layout;
    unsigned routed_replace; /* qualified bank-zero ordinary replace */
} PAL_VgaGuestProfile;
typedef enum PAL_VgaQualifiedBoard {
    PAL_VGA_QUALIFIED_NONE=0,
    PAL_VGA_QUALIFIED_86BOX_IBM_256,
    PAL_VGA_QUALIFIED_86BOX_ET4K_1024
} PAL_VgaQualifiedBoard;
const PAL_VgaGuestProfile *pal_vga_guest_profile(PAL_VgaQualifiedBoard,rg_offset);

/* Construct per-VM timing and port model from the same capabilities;
 * timing remains caller-owned. No board detection or clock guessing.
 * Caller must establish the image and profile refer to the same board.
 * Failure invalidates timing and leaves port model unchanged. */
int pal_vga_guest_profile_ports(const PAL_VgaGuestProfile *,PAL_VgaTiming *,
                 PAL_VgaPortModel *,const PAL_VgaRegisterState *,
                 const PAL_VgaTimingProfile *,rg_offset);

/* Select the qualified route only at an adapter-established bank-zero
 * baseline mapping; sequential decode remains with its board adapter.
 * No new chained write modes or nonzero bank support. */
int pal_vga_guest_profile_route(const PAL_VgaGuestProfile *,
                const PAL_VgaRegisterState *,rg_offset capacity,
                rg_offset physical,int writing,PAL_VgaCpuRoute *);
#endif
