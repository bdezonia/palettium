/* SPDX-License-Identifier: Apache-2.0 */
/* Exercise actual native transport C path. Only external CPU/PM
 * assembly entry points are stand-ins; not native permission proof. */
#include "pal_pm_native.h"
#include "pal_pm_selector.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>
static int observe_calls,enter_calls,leave_calls;
static unsigned flags;
void pal_pm_call16(unsigned short off,unsigned short sel,PAL_PmWords *w)
{
    unsigned cmd=w->dx;
    assert(off==0x1234u && sel==0x47u);
    w->ax=PAL_PM_REPLY; w->bx=PAL_PM_TAG; w->dx=PAL_PM_OK;
    if(cmd==PAL_PM_ENTER) {
        ++enter_calls; w->cx=0x27u; w->si=1; w->di=0;
    } else if(cmd==PAL_PM_LEAVE) {
        ++leave_calls; w->cx=PAL_PM_VERSION;
    } else {
        assert(cmd==PAL_PM_HELLO); w->cx=PAL_PM_VERSION; w->si=w->di=0;
    }
}
void pal_pm_observe16(unsigned short sel,PAL_PmSelectorObservation *o)
{
    assert(sel==0x27u); ++observe_calls;
    o->flags=(unsigned short)flags; o->cpl=3; o->rights=0xf200UL; o->limit=0xffffUL;
}
int main(void)
{
    PAL_PmClient c;
    PAL_PmEndpoint ep;
    ep.offset=0x1234u; ep.selector=0x47u;
    memset(&c,0,sizeof(c));
    flags=PAL_PM_SEL_ALL;
    assert(pal_pm_client_bind(&c,pal_pm_native_exchange,&ep));
    assert(observe_calls==0);
    assert(pal_pm_client_begin(&c)==PAL_PM_BEGIN_GRANTED);
    assert(observe_calls==1 && pal_pm_client_window(&c)==0x27u);
    assert(pal_pm_client_finish(&c,1));
    assert(observe_calls==1 && leave_calls==1);
    memset(&c,0,sizeof(c)); /* independent simulated session */
    flags=PAL_PM_SEL_LAR|PAL_PM_SEL_LSL|PAL_PM_SEL_VERR;
    assert(pal_pm_client_bind(&c,pal_pm_native_exchange,&ep));
    assert(pal_pm_client_begin(&c)==PAL_PM_BEGIN_FAULT);
    assert(enter_calls==2 && observe_calls==2);
    assert(c.phase==PAL_PM_CLIENT_FAULT && pal_pm_client_window(&c)==0);
    assert(!pal_pm_client_finish(&c,1));
    assert(pal_pm_client_begin(&c)==PAL_PM_BEGIN_FAULT);
    assert(enter_calls==2 && leave_calls==1);
    puts("PASS: native PM transport checks successful ENTER only; CPU rejection quarantines without selector exposure, retry or blind LEAVE");
    return 0;
}
