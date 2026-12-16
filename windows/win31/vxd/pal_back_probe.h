#ifndef PAL_BACK_PROBE_H
#define PAL_BACK_PROBE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vm_backing.h"
#include "pal_vmm_native.h"
#include "palquery.h"
#include "pal_back_protocol.h"

/* Fixed only in the diagnostic. Controller supports arbitrary pool size.
 * 3 records = system + two simultaneous guest contexts, 768KiB resident. */
#define PAL_BACK_SLOTS 3
typedef struct PAL_BackProbe {
    PAL_Win31Backing backing;
    PAL_Win31BackingVm slots[PAL_BACK_SLOTS];
    PAL_VgaPlaneIo plane_io;
    PAL_VgaContextIo binding;
    unsigned long installed,epoch,faults,tagged[PAL_BACK_SLOTS];
    unsigned long tag_writes,tag_checks,peak_live,hardware_calls;
} PAL_BackProbe;
int PAL_LIFE_CALL pal_back_control(PAL_BackProbe *,unsigned long,unsigned long,unsigned long);
int PAL_LIFE_CALL pal_back_reply(const PAL_BackProbe *,unsigned long,PAL_QueryFrame *);
#endif
