#ifndef PAL_WIN31_VDD_INGRESS_H
#define PAL_WIN31_VDD_INGRESS_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_entry.h"

/* Resident provenance of the actual native assembly entry. Single-CPU
 * Win386 callbacks, synchronous resident code, no yielding/reentry.
 * NOT an interrupt lock, raw-PM-alias proof or scheduler exclusion by
 * itself. Only the fixed native C dispatchers may open this record.
 * A nested non-query callback is terminal, even if it returns to C.
 * QUERY_ACCESS may independently return documented CF denial while
 * any other native callback is active. */
typedef enum PAL_VddIngressKind {
    PAL_VDD_INGRESS_NONE=0,PAL_VDD_INGRESS_CONTROL,PAL_VDD_INGRESS_IO,
    PAL_VDD_INGRESS_PAGE,PAL_VDD_INGRESS_SWITCH,PAL_VDD_INGRESS_PUBLIC,
    PAL_VDD_INGRESS_PM
} PAL_VddIngressKind;
typedef struct PAL_VddIngress {
    PAL_VddIngressKind kind;
    unsigned long a,b;
    const PAL_VddControlFrame *frame;
    unsigned poisoned;
} PAL_VddIngress;
int pal_win31_vdd_ingress_enter(PAL_VddIngressKind,unsigned long,unsigned long,
                              const PAL_VddControlFrame *);
int pal_win31_vdd_ingress_leave(PAL_VddIngressKind);
const PAL_VddIngress *pal_win31_vdd_ingress_current(void);
#endif
