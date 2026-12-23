#ifndef PAL_WIN31_VDD_PUBLIC_H
#define PAL_WIN31_VDD_PUBLIC_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_runtime.h"

/* Explicit restricted lab configurations may omit unsupported
 * providers; requests then take the existing terminal refusal, or
 * documented Query_Access CF denial. General session requires all. */
typedef struct PAL_VddPublicConfig {
    void *cookie;
    unsigned version;         /* actual Palettium service version, not VMM SDK */
    char identity[8];         /* resident ID of this implementation */
    /* Actual ring-0 caller/serialized lifetime authority. Must certify
     * early query independently of later active map/VM scope. */
    int (*scope)(void *,PAL_Win31VddService,const PAL_VddControlFrame *);
    /* Platform policy for VM type and PIF changes. State commits
     * only after success; these calls do not themselves select a VM. */
    int (*vm_policy)(void *,RG_VideoVmRef,PAL_Win31VddService,unsigned long);
    /* Real last video modification time (including direct writes)
     * and resident grab routine, not guessed success values. The lab
     * may register an endpoint that declines all unsupported attempts
     * (the callback has no success result); general capture still
     * requires a matched resident grabber/provider. */
    int (*mod_time)(void *,RG_VideoVmRef,unsigned long *);
    unsigned long (*grab)(void *);
    /* Actual message-mode authority/rendering; pointer for TEXT is
     * ring-0 ESI, NOT arbitrary VM address. CLEAR must fill dimensions. */
    int (*message)(void *,RG_VideoVmRef,PAL_Win31VddService,
                   const PAL_VddControlFrame *,unsigned long *,unsigned long *);
    /* Confirm actual native access for current physical owner; pure,
     * no new map or port grant. No default affirmative access. */
    int (*query_access)(void *,RG_VideoVmRef);
} PAL_VddPublicConfig;

typedef struct PAL_VddPublicContext {
    PAL_Win31VddRuntime *runtime;
    PAL_VddPublicConfig config;
    unsigned busy;
    unsigned system_pif,system_hidden,system_track;
    PAL_VddPresentation system_presentation;
} PAL_VddPublicContext;

int pal_win31_vdd_public_bind(PAL_VddPublicContext *,PAL_Win31VddRuntime *,
                             const PAL_VddPublicConfig *);
/* 1=normal service return (including Query_Access CF set), 0=no
 * valid documented return; bring-up fatal, never pretend successful.
 * Only specified outputs changed, all other registers/flags retained.
 * Service 0Dh returns for a qualified full-screen VM. A windowed guest
 * must have an armed deferred check and a matched provider. */
int pal_win31_vdd_public_service(PAL_VddPublicContext *,unsigned,PAL_VddControlFrame *);
extern PAL_VddPublicContext pal_vdd_public_context;
int PAL_LIFE_CALL pal_vdd_public_dispatch_native(unsigned,PAL_VddControlFrame *);
#endif
