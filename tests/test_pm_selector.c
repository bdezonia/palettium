/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_pm_selector.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    PAL_PmSelectorObservation o;
    unsigned cpl, bit, sel;
    for(cpl=1;cpl<=3;++cpl) {
        sel=0x24u|cpl;
        o.flags=PAL_PM_SEL_ALL; o.cpl=(unsigned short)cpl;
        o.limit=0xffffUL; o.rights=0x9200UL|((unsigned long)cpl<<13);
        assert(pal_pm_selector_is_window((unsigned short)sel,&o));
        o.rights|=0x100UL; /* accessed may vary */
        assert(pal_pm_selector_is_window((unsigned short)sel,&o));
        for(bit=0;bit<4;++bit) {
            o.flags=(unsigned short)(PAL_PM_SEL_ALL^(1u<<bit));
            assert(!pal_pm_selector_is_window((unsigned short)sel,&o));
        }
        o.flags=PAL_PM_SEL_ALL;
        for(bit=9;bit<=23;++bit) {
            if(bit>=16 && bit<=19) continue; /* undefined LAR bits */
            o.rights^=1UL<<bit;
            assert(!pal_pm_selector_is_window((unsigned short)sel,&o));
            o.rights^=1UL<<bit;
        }
        o.limit=0xfffeUL; assert(!pal_pm_selector_is_window((unsigned short)sel,&o));
        o.limit=0x10000UL; assert(!pal_pm_selector_is_window((unsigned short)sel,&o));
        o.limit=0xffffUL;
        assert(!pal_pm_selector_is_window((unsigned short)(sel&~4u),&o));
        assert(!pal_pm_selector_is_window((unsigned short)(sel&7u),&o));
        assert(!pal_pm_selector_is_window((unsigned short)(sel^1u),&o));
        assert(!pal_pm_selector_is_window((unsigned short)sel,0));
    }
    o.cpl=0; assert(!pal_pm_selector_is_window(0x24,&o));
    o.cpl=4; assert(!pal_pm_selector_is_window(0x24,&o));
    puts("PASS: PM CPU-side descriptor qualification rejects missing flags, privilege/type/presence/size/limit errors");
    return 0;
}
