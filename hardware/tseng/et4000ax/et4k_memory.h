#ifndef PAL_ET4K_MEMORY_H
#define PAL_ET4K_MEMORY_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "et4k_state.h"
#include "vga_memory.h"

/* Both nibbles name installed sequential plane pages. Not the
 * independent packed rendering-bank capacity. */
int et4k_memory_bank_valid(rg_offset capacity,rg_u8 bank);

/* Resolve a byte in an explicitly recognized ET4000AX sequential
 * A000 window, using authoritative (live shadow or private context)
 * extension inventory plus separately tracked read/write 3CD bank.
 * Never consult the physical device, never infer packed chain4
 * address translation. Caller invalidates stale inventory on unknown
 * extension activity. Both selectors must be in installed capacity. */
int et4k_memory_sequential(const PAL_VgaRegisterState *, const ET4K_ExtRegisters *,
                           rg_offset capacity, rg_offset physical, int writing,
                           PAL_VgaMemAddress *);
/* Byte location ONLY, for the explicit v0263 86Box ET4000AX 1MiB
 * mode-2E segmented ordinary packed replace profile. Caller selects
 * that qualified board and supplies trusted register/extension state;
 * both bank nibbles are independently legal 64KiB packed segments.
 * This does NOT resolve the latch row or enable private VM routed I/O.
 * No other capacities or alternate extension inventories inferred. */
int et4k_memory_packed_location(const PAL_VgaRegisterState *,const ET4K_ExtRegisters *,
                          rg_offset capacity,rg_offset physical,int writing,PAL_VgaMemLocation *);

/* Qualified BIOS-like chain4 packed/odd-even aligned routes at
 * bank zero only. Any other selector or nonsegmented mapping refuses.
 * No assumption of bank scaling in chained configurations. */
int et4k_memory_route(const PAL_VgaRegisterState *,const ET4K_ExtRegisters *,
                      rg_offset capacity,rg_offset physical,PAL_VgaCpuRoute *);
#endif
