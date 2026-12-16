#ifndef PAL_VMM_ALLOC_H
#define PAL_VMM_ALLOC_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_alloc.h"

/* Flat Win386 system-memory service seam. Platform supplies allocation
 * of fixed, zero-initialized, resident pages; not guest mappings.
 * A nonzero returned handle means a lease exists even if linear==NULL.
 * Zero handle guarantees no lease. Handle and linear address are
 * independent. Free failure must leave both live for retry.
 * No native service ABI is assumed by this C module. */
typedef struct PAL_Win31PageServices {
    void *cookie;
    unsigned long (*allocate)(void *,unsigned long,rg_u8 **);
    int (*release)(void *,unsigned long);
} PAL_Win31PageServices;

typedef struct PAL_Win31PageBlock {
    PAL_Win31PageServices services;
    RG_VideoStore *lease;
    unsigned long handle;
    rg_u8 *linear;
    rg_offset capacity;
} PAL_Win31PageBlock;

/* One stable zero-initialized block per outstanding image, reusable
 * after release. No limit on number of blocks in this adapter.
 * Only exact multiples of 4096 bytes, up to the 32-bit address range.
 * Read/write are bounded CPU copies in private storage, never VRAM. */
int pal_win31_page_allocator(PAL_Win31PageBlock *,const PAL_Win31PageServices *,
                            RG_VideoStoreAllocator *);
#endif
