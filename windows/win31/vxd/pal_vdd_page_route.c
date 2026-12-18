/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_page_route.h"
PAL_Win31VddPageRoute pal_vdd_page_route;

int PAL_LIFE_CALL pal_vdd_page_resolve_native(unsigned long page,unsigned long vm)
{
    PAL_Win31VddPageRoute *p=&pal_vdd_page_route;
    PAL_VddFenceResult rc;
    /* Hook_V86_Page must resolve or take terminal disposition. No
     * optimistic return for a guest, invalid frame or reentry. */
    if(p->failed || p->busy || !p->fence || !p->map || !p->context ||
       p->context->fence!=p->fence || !p->fence->scope ||
       pal_vdd_sched_current()!=vm || !p->fence->scope(p->fence->scope_cookie,vm) ||
       !pal_win31_vdd_context_owner(p->context,p->map,vm)) {
        p->failed=1; return 0;
    }
    p->busy=1;
    /* Record possible writes only for a DIRECT candidate, BEFORE
     * even attempting the mapping. MEDIATE is not a native success:
     * no qualified fault decode/retirement yet. Keep this distinction
     * for a future mediation route, but use terminal disposition now. */
    p->admission=pal_win31_vdd_context_page(p->context,page);
    if(p->admission!=PAL_VGA_ADMIT_DIRECT) {
        p->busy=0; p->failed=1; return 0;
    }
    rc=pal_win31_vdd_owner_page(p->fence,p->map,vm,page,&p->report);
    p->busy=0;
    if(p->failed || rc!=PAL_VDD_FENCE_OWNER_PAGE) {
        p->failed=1; return 0;
    }
    return 1;
}
