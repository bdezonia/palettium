/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_pm_native.h"
#ifdef __WATCOMC__
typedef char pm_native_words[sizeof(PAL_PmWords)==12?1:-1];
extern void __far __cdecl pal_pm_call16(unsigned short,unsigned short,
                                        PAL_PmWords __far *);
int pal_pm_native_exchange(void *cookie,PAL_PmWords *w)
{
    const PAL_PmEndpoint *ep=(const PAL_PmEndpoint *)cookie;
    if(!ep || !ep->selector || !w) return 0;
    /* Caller supplies a previously qualified immutable endpoint.
     * No guest address passed over the VxD API; the assembly only
     * uses this local buffer to marshal six register words. */
    pal_pm_call16(ep->offset,ep->selector,w);
    return 1; /* executed, NOT a valid reply or success */
}
#endif
