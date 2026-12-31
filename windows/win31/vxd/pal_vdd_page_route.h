#ifndef PAL_WIN31_VDD_PAGE_ROUTE_H
#define PAL_WIN31_VDD_PAGE_ROUTE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_context.h"

/* One selected, resident page router. Direct mappings and exact
 * retired MOVs are different success paths. No scope default:
 * in addition to the all-VM fence's PM/scheduler scope, the
 * retirement callback must prove the actual V86 instruction
 * context, including debugger/interrupt-shadow exclusion. */
/* First failed decision of the actual selected page route. Pure
 * diagnostics, not an authorization or new completion status. */
typedef enum PAL_VddPageFailure {
    PAL_PAGE_FAIL_NONE=0, PAL_PAGE_FAIL_INPUT, PAL_PAGE_FAIL_BINDING,
    PAL_PAGE_FAIL_PHASE, PAL_PAGE_FAIL_REGISTERED, PAL_PAGE_FAIL_NO_SCOPE,
    PAL_PAGE_FAIL_REENTRY, PAL_PAGE_FAIL_CURRENT, PAL_PAGE_FAIL_PLATFORM,
    PAL_PAGE_FAIL_PRODUCER, PAL_PAGE_FAIL_MAP, PAL_PAGE_FAIL_VM,
    PAL_PAGE_FAIL_CLASSIFY, PAL_PAGE_FAIL_OWNER, PAL_PAGE_FAIL_ADMISSION,
    PAL_PAGE_FAIL_FENCE, PAL_PAGE_FAIL_RETIRE
} PAL_VddPageFailure;
typedef struct PAL_Win31VddPageRoute {
    const PAL_Win31VddFence *fence;
    RG_VideoMap *map;
    PAL_Win31VddContext *context;
    PAL_Win31GuestLookup lookup;
    void *lookup_cookie;
    const PAL_Win31V86Io *client;
    PAL_Win31PageScope retire_scope;
    void *retire_cookie;
    int (*map_text)(void *,RG_VideoVmRef);
    void *text_cookie;
    PAL_VddFenceReport report;
    PAL_VgaOwnerAdmission admission;
    PAL_Win31PageResult completion;
    PAL_VddPageFailure failure;
    RG_VideoVmRef active;
    unsigned failed,busy;
} PAL_Win31VddPageRoute;

/* After real system bootstrap. Does not manufacture scope or
 * prove native retirement; missing configuration refuses it.
 * The caller keeps all associated objects resident. */
int pal_win31_vdd_page_route_bind(PAL_Win31VddPageRoute *,
    RG_VideoMap *,PAL_Win31VddContext *,PAL_Win31GuestLookup,void *,
    const PAL_Win31V86Io *,PAL_Win31PageScope,void *);
int pal_win31_vdd_page_route_resolve(PAL_Win31VddPageRoute *,
                                    unsigned long,unsigned long);
/* Encodes retained evidence into ISABugger stage/detail; no reads
 * of hardware/VMM and no interpretation as permission. */
unsigned pal_win31_vdd_page_diagnostic(const PAL_Win31VddPageRoute *,unsigned long page);
unsigned long pal_win31_vdd_page_layout_diagnostic(const PAL_Win31VddPageRoute *,unsigned long page);
extern PAL_Win31VddPageRoute pal_vdd_page_route;
#endif
