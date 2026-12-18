/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_selected.h"

/* Actual resident DDB instances, not probe or test globals. */
PAL_Win31VddControlContext pal_vdd_control_context;
PAL_Win31VddIoContext pal_vdd_io_context;
PAL_Win31VddSwitch pal_vdd_switch_context;
static PAL_VddSelected selected;

unsigned PAL_LIFE_CALL pal_vdd_control_dispatch_native(const PAL_VddControlFrame *f)
{
    return pal_win31_vdd_selected_control(&selected,&pal_vdd_control_context,
        &pal_vdd_io_context,&pal_vdd_switch_context,&pal_vdd_page_route,
        &pal_vdd_public_context,&pal_vdd_pm_context,pal_vdd_platform_config,f);
}
