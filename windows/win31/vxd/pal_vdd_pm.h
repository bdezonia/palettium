#ifndef PAL_WIN31_VDD_PM_H
#define PAL_WIN31_VDD_PM_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_runtime.h"

/* PM API callback EBX=VM, EBP=client register structure. This is not
 * the ring-0 service PUSHAD envelope nor a V86 instruction retirement.
 * Only these six GPRs and CF may be returned by a qualified API policy;
 * never modify CS:EIP, SS:ESP, selector words or the kernel stack.
 * A function requiring a guest buffer must independently qualify it. */
enum { PAL_PM_EAX, PAL_PM_EBX, PAL_PM_ECX, PAL_PM_EDX,
       PAL_PM_ESI, PAL_PM_EDI, PAL_PM_GPRS };
/* Matched private guest lab only. Never send to a stock VDD. */
#define PAL_PM_GRAB_QUERY 0x50470101UL
#define PAL_PM_GRAB_READ  0x50470102UL
#define PAL_PM_GRAB_REPLY 0x50470100UL
#define PAL_PM_CF 0x40u
typedef struct PAL_VddPmRequest {
    unsigned long gpr[PAL_PM_GPRS],ip,cs,flags,sp,ss;
} PAL_VddPmRequest;
typedef struct PAL_VddPmReply {
    unsigned mask; /* bit per GPR, PAL_PM_CF for carry */
    unsigned long gpr[PAL_PM_GPRS];
    unsigned carry;
} PAL_VddPmReply;
typedef struct PAL_VddPmConfig {
    void *cookie;
    /* Actual selected native callback/serialized scope, pure; valid
     * throughout policy evaluation and native publication. */
    int (*scope)(void *,unsigned long,unsigned long);
    /* Exact matched API contract. 0=no qualified reply (fatal);
     * 1=specified reply, including a documented refusal when applicable.
     * Must not modify the client frame or independently publish results.
     * NULL allowed only in explicit system-only lab (all calls terminal). */
    int (*request)(void *,const PAL_VddPmRequest *,PAL_VddPmReply *);
} PAL_VddPmConfig;
typedef struct PAL_VddPmContext {
    PAL_Win31VddRuntime *runtime;
    PAL_VddPmConfig config;
    unsigned busy,failed;
} PAL_VddPmContext;

int pal_win31_vdd_pm_bind(PAL_VddPmContext *,PAL_Win31VddRuntime *,
                         const PAL_VddPmConfig *);
int pal_win31_vdd_pm_dispatch(PAL_VddPmContext *,unsigned long,unsigned long);
extern PAL_VddPmContext pal_vdd_pm_context;
int PAL_LIFE_CALL pal_vdd_pm_dispatch_native(unsigned long,unsigned long);
#endif
