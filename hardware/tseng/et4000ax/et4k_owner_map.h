#ifndef PAL_ET4K_OWNER_MAP_H
#define PAL_ET4K_OWNER_MAP_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "et4k_context.h"
#include "vga_owner_map.h"

/* Caller-owned ET4000-specific mapping state, not visible to the
 * platform. Binding selects the tested 86Box 1MiB profile only. */
typedef struct ET4K_OwnerMapState {
    ET4K_ExtRegisters regs;
    /* Physical owner observation only. Never saved or replayed. */
    rg_u8 cr31,cr31_seen,key_seen,setup_verified,text_verified;
    rg_u8 system_only,attr_stage,disable_pending,disable_seen;
} ET4K_OwnerMapState;
int et4k_owner_map_bind(PAL_VgaOwnerMap *,ET4K_OwnerMapState *,
                         const ET4K_ContextIo *);
#endif
