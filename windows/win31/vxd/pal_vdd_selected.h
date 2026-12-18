#ifndef PAL_WIN31_VDD_SELECTED_H
#define PAL_WIN31_VDD_SELECTED_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_public.h"
#include "pal_vdd_pm.h"

/* Exactly one selected native platform must supply this resident
 * configuration at Sys_Critical_Init, BEFORE resource reservation.
 * No hardware access, allocations, hooks, or VMM reentry during
 * configuration construction. A missing platform is a link error.
 * Pointer members must refer to stable resident objects. */
typedef struct PAL_VddSelectedConfig {
    PAL_Win31VddRuntimeConfig runtime;
    PAL_VddPublicConfig public_services;
    PAL_VddPmConfig pm;
} PAL_VddSelectedConfig;
int pal_vdd_platform_config(PAL_VddSelectedConfig *);
/* Only the selected provider uses this stable association; not a guest API. */
PAL_Win31VddRuntime *pal_win31_vdd_selected_runtime(void);

typedef struct PAL_VddSelected {
    PAL_Win31VddRuntime runtime;
    unsigned attempted,bound;
} PAL_VddSelected;
typedef int (*PAL_VddSelectedProvider)(PAL_VddSelectedConfig *);
unsigned pal_win31_vdd_selected_control(PAL_VddSelected *,
    PAL_Win31VddControlContext *,PAL_Win31VddIoContext *,
    PAL_Win31VddSwitch *,PAL_Win31VddPageRoute *,
    PAL_VddPublicContext *,PAL_VddPmContext *,
    PAL_VddSelectedProvider,const PAL_VddControlFrame *);
#endif
