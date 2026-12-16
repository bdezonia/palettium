#ifndef PAL_PORT_PROBE_H
#define PAL_PORT_PROBE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "palquery.h"
#include "pal_port_protocol.h"
#include "pal_vm_events.h"

typedef struct PAL_PortGuest {
    unsigned long handle,generation,ready,reads;
} PAL_PortGuest;
typedef struct PAL_PortProbe {
    unsigned long system,requested,installed,closing,fault,unexpected,last_generation;
    PAL_PortGuest guest[2];
} PAL_PortProbe;
/* Native seam: only the fixed diagnostic port; never untrap or call
 * real I/O. Installation returns success iff VMM cleared carry.
 * Local enable has NO success return: observation proves the trap. */
int PAL_LIFE_CALL pal_port_native_install(void);
void PAL_LIFE_CALL pal_port_native_local(unsigned long);
int PAL_LIFE_CALL pal_port_control(PAL_PortProbe *,unsigned long,unsigned long,unsigned long);
int PAL_LIFE_CALL pal_port_reply(const PAL_PortProbe *,unsigned long,PAL_QueryFrame *);
unsigned long PAL_LIFE_CALL pal_port_event(PAL_PortProbe *,unsigned long,unsigned long,
                                           unsigned long,unsigned long);
#endif
