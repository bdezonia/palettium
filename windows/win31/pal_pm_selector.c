/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_pm_selector.h"
#ifdef __WATCOMC__
#include <stddef.h>
typedef char pm_obs_size[sizeof(PAL_PmSelectorObservation)==12 &&
    offsetof(PAL_PmSelectorObservation,rights)==4 &&
    offsetof(PAL_PmSelectorObservation,limit)==8?1:-1];
#endif
int pal_pm_selector_is_window(unsigned short sel,const PAL_PmSelectorObservation *o)
{
    unsigned long expected;
    if(!o || o->flags!=PAL_PM_SEL_ALL || !o->cpl || o->cpl>3 ||
       !(sel&4u) || !(sel&0xfff8u) || (sel&3u)!=o->cpl ||
       o->limit!=0xffffUL) return 0;
    /* LAR's defined fields: descriptor access byte and high flags.
     * Ignore accessed (bit 8), and architecturally undefined fields. */
    expected=0x9200UL|((unsigned long)o->cpl<<13);
    return (o->rights&0x00f0fe00UL)==expected;
}
