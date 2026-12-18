/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_ingress.h"

static PAL_VddIngress current;
int pal_win31_vdd_ingress_enter(PAL_VddIngressKind kind,unsigned long a,unsigned long b,
                              const PAL_VddControlFrame *frame)
{
    if(current.kind!=PAL_VDD_INGRESS_NONE) {
        current.poisoned=1; return 0;
    }
    if(kind<PAL_VDD_INGRESS_CONTROL || kind>PAL_VDD_INGRESS_PM ||
       (!!frame!=(kind==PAL_VDD_INGRESS_CONTROL || kind==PAL_VDD_INGRESS_PUBLIC)))
        return 0;
    current.kind=kind;
    current.a=a; current.b=b; current.frame=frame; current.poisoned=0;
    return 1;
}
int pal_win31_vdd_ingress_leave(PAL_VddIngressKind kind)
{
    int ok=current.kind==kind && !current.poisoned;
    if(current.kind!=kind) { current.poisoned=1; return 0; }
    current.a=current.b=0; current.frame=0; current.poisoned=0;
    current.kind=PAL_VDD_INGRESS_NONE;
    return ok;
}
const PAL_VddIngress *pal_win31_vdd_ingress_current(void)
{
    return &current;
}
