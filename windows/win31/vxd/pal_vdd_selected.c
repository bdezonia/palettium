/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_lab_trace.h"
#include "pal_vdd_selected.h"
#include <string.h>

unsigned pal_win31_vdd_selected_control(PAL_VddSelected *s,
    PAL_Win31VddControlContext *c,PAL_Win31VddIoContext *io,
    PAL_Win31VddSwitch *sw,PAL_Win31VddPageRoute *page,
    PAL_VddPublicContext *pub,PAL_VddPmContext *pm,
    PAL_VddSelectedProvider provider,const PAL_VddControlFrame *f)
{
    PAL_VddSelectedConfig cfg;
    if(!s || !c || !io || !sw || !page || !pub || !pm || !f)
        return PAL_VDD_CONTROL_FATAL;
    if(!s->bound) {
        if(f->eax!=PAL_VM_SYS_CRITICAL_INIT) return PAL_VDD_CONTROL_FATAL;
        if(s->attempted) return PAL_VDD_CONTROL_VETO;
        s->attempted=1;
        memset(&cfg,0,sizeof(cfg));
        if((PAL_TRACE(0x11u,0), !provider || !provider(&cfg)) ||
           (PAL_TRACE(0x12u,0), !pal_win31_vdd_runtime_bind(&s->runtime,c,io,sw,page,&cfg.runtime)) ||
           (PAL_TRACE(0x13u,0), !pal_win31_vdd_public_bind(pub,&s->runtime,&cfg.public_services)) ||
           (PAL_TRACE(0x14u,0), !pal_win31_vdd_pm_bind(pm,&s->runtime,&cfg.pm))) {
            /* No VMM resource call on incomplete composition. Never
             * retry or allow partially bound objects to start. */
            s->runtime.failed=1;
            return PAL_VDD_CONTROL_VETO;
        }
        s->bound=1;
    }
    PAL_TRACE(0x15u,f->eax);
    return pal_win31_vdd_control_step(c,f);
}
