#ifndef PAL_WIN31_VDD_PAGE_ROUTE_H
#define PAL_WIN31_VDD_PAGE_ROUTE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_context.h"

/* One selected, resident page router. Direct mappings and exact
 * retired MOVs are different success paths. No scope default:
 * in addition to the all-VM fence's PM/scheduler scope, the
 * retirement callback must prove the actual V86 instruction
 * context, including debugger/interrupt-shadow exclusion. */
typedef struct PAL_Win31VddPageRoute {
    const PAL_Win31VddFence *fence;
    RG_VideoMap *map;
    PAL_Win31VddContext *context;
    PAL_Win31GuestLookup lookup;
    void *lookup_cookie;
    const PAL_Win31V86Io *client;
    PAL_Win31PageScope retire_scope;
    void *retire_cookie;
    PAL_VddFenceReport report;
    PAL_VgaOwnerAdmission admission;
    PAL_Win31PageResult completion;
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
extern PAL_Win31VddPageRoute pal_vdd_page_route;
#endif
