#ifndef PAL_WIN31_VDD_PAGE_ROUTE_H
#define PAL_WIN31_VDD_PAGE_ROUTE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_context.h"
/* Selected VDD resident router sets these associations once, after
 * initial bootstrap. Default zero refuses. The physical-owner branch
 * is implemented; virtual guest instruction/page backing and message
 * mode must be routed separately before a deployable VDD exists. */
typedef struct PAL_Win31VddPageRoute {
    const PAL_Win31VddFence *fence;
    const RG_VideoMap *map;
    PAL_Win31VddContext *context; /* exact owner backend; admit direct reach */
    PAL_VddFenceReport report;
    PAL_VgaOwnerAdmission admission; /* policy result, not native disposition */
    unsigned failed,busy;
} PAL_Win31VddPageRoute;
extern PAL_Win31VddPageRoute pal_vdd_page_route;
#endif
