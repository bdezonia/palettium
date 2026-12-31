#ifndef PAL_RET_PROBE_H
#define PAL_RET_PROBE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_ret_protocol.h"
#include "palquery.h"
#include "pal_vm_events.h"
#include "pal_v86_client.h"
#include "pal_vmm_native.h"

/* One-shot isolated probe, one guest lifetime only. No production route.
 * Addresses from native services only, never supplied flat by the guest. */
typedef struct PAL_RetProbe {
    unsigned long system,guest,live,reserved,hooked,closing;
    unsigned long state,reason,block,backing,pfn;
    unsigned long code,code_pfn,code_cs,code_ip;
    unsigned long faults,steps,first_flags,last_flags,value,mapped,busy;
    unsigned long preflight,observed,global_claim,system_claim,prior_pte;
    unsigned long early_claim,early_readback;
    unsigned long alloc_detail,alloc_linear,alloc_checked,alloc_count,alloc_pte;
    PAL_Win31V86Client client;
    unsigned long arm_stage;
    unsigned long cycles,detach,offset_error;
    unsigned long context[4][4]; /* CB word 0, tick, reentry, debugger+valid */
} PAL_RetProbe;

enum { PAL_R_REASON_NONE=0, PAL_R_REASON_RESERVATION, PAL_R_REASON_ALLOC,
       PAL_R_REASON_CLIENT, PAL_R_REASON_CODE, PAL_R_REASON_MAP,
       PAL_R_REASON_CLOSE, PAL_R_REASON_EVENT, PAL_R_REASON_DECODE,
       PAL_R_REASON_PUBLISH, PAL_R_REASON_FINISH, PAL_R_REASON_TEARDOWN,
       PAL_R_REASON_CONTEXT };
unsigned long PAL_LIFE_CALL pal_ret_native_status(unsigned long);
unsigned long PAL_LIFE_CALL pal_ret_native_reentry(void);
unsigned long PAL_LIFE_CALL pal_ret_native_debug(void);
unsigned long PAL_LIFE_CALL pal_guest_system_ms(void);

int PAL_LIFE_CALL pal_ret_control(PAL_RetProbe *,unsigned long,unsigned long,unsigned long);
int PAL_LIFE_CALL pal_ret_reply(PAL_RetProbe *,unsigned long,PAL_QueryFrame *);
int PAL_LIFE_CALL pal_ret_fault(PAL_RetProbe *,unsigned long,unsigned long);

/* Native service boundary. Fixed D0 page only for assignment, hook,
 * mapping and closure. PTE helper is a read-only query. */
int PAL_LIFE_CALL pal_ret_native_query(unsigned long,unsigned long *);
int PAL_LIFE_CALL pal_ret_native_assign(void);
int PAL_LIFE_CALL pal_ret_native_hook(void);
unsigned long PAL_LIFE_CALL pal_ret_native_current(void);
int PAL_LIFE_CALL pal_ret_native_pte(unsigned long,unsigned long *);
unsigned long PAL_LIFE_CALL pal_ret_native_client(unsigned long,unsigned long *);
int PAL_LIFE_CALL pal_ret_native_map(unsigned long,unsigned long);
int PAL_LIFE_CALL pal_ret_native_close(unsigned long);
unsigned long PAL_LIFE_CALL pal_ret_native_nul(void);
/* Native memory access after the checks in the probe. Separate for
 * host tests which do not dereference emulated linear addresses. */
unsigned long PAL_LIFE_CALL pal_ret_native_frame_address(PAL_QueryFrame *);
rg_u8 PAL_LIFE_CALL pal_ret_native_read(unsigned long);
void PAL_LIFE_CALL pal_ret_native_write(unsigned long,rg_u8);
void PAL_LIFE_CALL pal_ret_native_write32(unsigned long,unsigned long);
#endif
