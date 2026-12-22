#ifndef PAL_ET4K_CONTEXT_H
#define PAL_ET4K_CONTEXT_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_context.h"
#include "et4k_state.h"

/* Same stable adapter for all clients; each image.extra points to a
 * distinct ET4K_ExtRegisters. ensure_key establishes/verifies known
 * KEY access at the explicitly qualified quiet boundary (including
 * after synchronous reset). Caller handles cache invalidation,
 * board-specific timing/KEY eligibility and actual exclusive access. */
typedef struct ET4K_ContextIo {
    PAL_VgaContextIo base;
    void *key_cookie;
    int (*ensure_key)(void *);
} ET4K_ContextIo;
int et4k_context_init(ET4K_ContextIo *,const PAL_VgaPlaneIo *,rg_offset capacity,
                       void *key_cookie,int (*ensure_key)(void *));
/* Recover the typed adapter only from its own initialized base. */
const ET4K_ContextIo *et4k_context_from_base(const PAL_VgaContextIo *);
/* Pure private copy for the VM seed path. Same exact initialized
 * ET4000AX binding; source has qualified segmented extension state.
 * No KEY access, port I/O or timing programming. */
int et4k_context_seed_extra(const PAL_VgaContextIo *,void *,const void *);
/* Initial ordinary text only: firmware-qualified bank zero.
 * Copy using the same typed extension validator, no register I/O. */
int et4k_context_seed_text_extra(const PAL_VgaContextIo *,void *,const void *);
#endif
