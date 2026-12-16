#ifndef PAL_MEM_PROBE_H
#define PAL_MEM_PROBE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vmm_alloc.h"
#include "palquery.h"
#include "pal_mem_protocol.h"

typedef struct PAL_MemSlot {
    PAL_Win31PageBlock block;
    RG_VideoStoreAllocator allocator;
    RG_VideoStore store;
} PAL_MemSlot;

typedef struct PAL_MemProbe {
    unsigned long installed,runs,status,checks,acquired,freed,pending;
    unsigned long pages[2],error,failed_block,failed_offset,verified;
    PAL_MemSlot slots[2];
} PAL_MemProbe;

/* Native wrappers implement documented Win3.1 VMM stack ABI. The same
 * symbols are defined by host mocks for fault-injection tests. */
unsigned long PAL_LIFE_CALL pal_mem_native_allocate(void *,unsigned long,rg_u8 **);
unsigned long PAL_LIFE_CALL pal_mem_native_info(void *,unsigned long,rg_u8 **);
int PAL_LIFE_CALL pal_mem_native_free(void *,unsigned long);
int PAL_LIFE_CALL pal_mem_control(PAL_MemProbe *,unsigned long,unsigned long,unsigned long);
int PAL_LIFE_CALL pal_mem_reply(const PAL_MemProbe *,unsigned long,PAL_QueryFrame *);
#endif
