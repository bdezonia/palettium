/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_pm_native.h"
#include "pal_pm_selector.h"
#ifdef __WATCOMC__
typedef char pm_native_words[sizeof(PAL_PmWords)==12?1:-1];
extern void __far __cdecl pal_pm_call16(unsigned short,unsigned short,
                                        PAL_PmWords __far *);
int pal_pm_native_exchange(void *cookie,PAL_PmWords *w)
{
    const PAL_PmEndpoint *ep=(const PAL_PmEndpoint *)cookie;
    unsigned short cmd;
    PAL_PmSelectorObservation obs;
    if(!ep || !ep->selector || !w) return 0;
    /* Caller supplies a previously qualified immutable endpoint.
     * No guest address passed over the VxD API; the assembly only
     * uses this local buffer to marshal six register words. */
    cmd=w->dx;
    pal_pm_call16(ep->offset,ep->selector,w);
    /* Necessary CPU-side check, not a hardware grant proof. No
     * system call, selector load, or aperture access while active.
     * Treat refusal as uncertain transport: server may have granted
     * a lease. Do not expose the selector or send a guessed LEAVE. */
    if(cmd==PAL_PM_ENTER && w->ax==PAL_PM_REPLY && w->bx==PAL_PM_TAG &&
       w->dx==PAL_PM_OK) {
        pal_pm_observe16(w->cx,&obs);
        if(!pal_pm_selector_is_window(w->cx,&obs)) return 0;
    }
    return 1; /* executed, NOT a valid reply or success */
}
#endif
