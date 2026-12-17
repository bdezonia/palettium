#ifndef PAL_WIN31_VDD_PM_H
#define PAL_WIN31_VDD_PM_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_switch.h"
#include "../pal_pm_protocol.h"

/* Only VMM's actual PM API prefix, never a caller-supplied pointer.
 * Native offsets match the Client_Register_Struc saved GPRs. */
typedef struct PAL_VddPmFrame {
    unsigned long edi,esi,ebp,reserved,ebx,edx,ecx,eax;
} PAL_VddPmFrame;
/* Mandatory proof of actual selected VDD, cooperating producer
 * identity AND serialized nonblocking callback domain. System VM
 * alone is not identity. Pure and stable for the whole callback;
 * no default, no claim that magic or tokens are authentication.
 * Frame supplied by VMM; platform may qualify its actual call
 * context, not trust a client-provided selector/address. */
typedef int (*PAL_VddPmProof)(void *,unsigned long,const PAL_VddPmFrame *);
typedef struct PAL_Win31VddPmContext {
    const PAL_Win31VddControlContext *control;
    const RG_VideoMap *map;
    RG_VideoProducer *producer;
    PAL_VddPmProof proof;
    void *proof_cookie;
    PAL_Win31VddInterval *interval; /* required; owns aperture and lease */
    PAL_Win31VddSwitch *switcher; /* required for native entry */
} PAL_Win31VddPmContext;
/* 0: unrecognized; preserve all client words, forward to PUBLIC PM
 * dispatcher. 1: recognized private request; update six low words
 * only. 2: terminal scheduler failure, MUST NOT return to client.
 * A denial is a well-formed private reply; no guest addresses,
 * caller-selected raw mapping or hardware access. Verified ENTER grants
 * the private selector/token; only fully revoked LEAVE can schedule a
 * one-shot event (never runs a transition inline). Called only
 * from actual PM API, never V86 handler. All work synchronous. */
int pal_win31_vdd_pm_reply(const PAL_Win31VddPmContext *,unsigned long,
                           PAL_VddPmFrame *);
/* Selected VDD provides the immutable real association. Intentionally
 * unresolved: private bridge is not the public PAL_VDD_PM_API. */
extern const PAL_Win31VddPmContext pal_vdd_pm_context;
int PAL_LIFE_CALL pal_vdd_pm_reply_native(unsigned long,PAL_VddPmFrame *);
#endif
