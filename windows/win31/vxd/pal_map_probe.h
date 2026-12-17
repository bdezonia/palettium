#ifndef PAL_MAP_PROBE_H
#define PAL_MAP_PROBE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "palquery.h"
#include "pal_map_protocol.h"
#include "pal_vm_events.h"
#include "pal_vmm_native.h"

typedef struct PAL_MapGuest {
    unsigned long vm,gen,block,attempted,verified,stage;
} PAL_MapGuest;

typedef struct PAL_MapProbe {
    unsigned long system,requested,area,nul,nul_frame,system_ok,closing,fault;
    unsigned long generation,revoked,released;
    PAL_MapGuest guest[2];
} PAL_MapProbe;

/* Reserve precisely one V86 page, return linear address (not PFN).
 * Map only one page at a caller-proven reserved V86 page number.
 * Read ONLY copied PTEs; vm=0 denotes a system allocation's linear
 * address, otherwise VMM's high alias of the specified live VM. */
unsigned long PAL_LIFE_CALL pal_map_native_reserve(void);
unsigned long PAL_LIFE_CALL pal_map_native_nul(void);
int PAL_LIFE_CALL pal_map_native_map(unsigned long,unsigned long,unsigned long);
int PAL_LIFE_CALL pal_map_native_pte(unsigned long,unsigned long,unsigned long *);

int PAL_LIFE_CALL pal_map_control(PAL_MapProbe *,unsigned long,unsigned long,unsigned long);
int PAL_LIFE_CALL pal_map_reply(const PAL_MapProbe *,unsigned long,PAL_QueryFrame *);
#endif
