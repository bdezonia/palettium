#ifndef PAL_WIN31_PM_CLIENT_H
#define PAL_WIN31_PM_CLIENT_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_pm_protocol.h"

/* A synchronous register transport to an independently qualified
 * Palettium PM endpoint. A result of zero is UNCERTAIN, not proof
 * the server did not act. No call of an arbitrary OEM entry point.
 * Caller serializes entry with all DRV producers and handles
 * nonparticipating paths separately. Never call USER/GDI or spin. */
typedef int (*PAL_PmExchange)(void *,PAL_PmWords *);
typedef enum PAL_PmClientPhase {
    PAL_PM_CLIENT_EMPTY=0,PAL_PM_CLIENT_IDLE,PAL_PM_CLIENT_CALLING,
    PAL_PM_CLIENT_ACTIVE,PAL_PM_CLIENT_FAULT
} PAL_PmClientPhase;
typedef struct PAL_PmClient {
    PAL_PmClientPhase phase;
    PAL_PmExchange exchange;
    void *cookie;
    unsigned long token,last_token;
    unsigned short selector; /* valid only while ACTIVE */
} PAL_PmClient;
/* Bind once, only after independently identifying actual endpoint.
 * HELLO does not authorize hardware. No recovery/rebinding. */
int pal_pm_client_bind(PAL_PmClient *,PAL_PmExchange,void *);
typedef enum PAL_PmBeginResult {
    PAL_PM_BEGIN_FAULT=0,PAL_PM_BEGIN_DEFER,PAL_PM_BEGIN_GRANTED
} PAL_PmBeginResult;
PAL_PmBeginResult pal_pm_client_begin(PAL_PmClient *);
int pal_pm_client_active(const PAL_PmClient *);
/* Local private window for this exact operation only. Never cache across
 * completion; not native permissions proof. Zero if not active. */
unsigned short pal_pm_client_window(const PAL_PmClient *);
/* Complete is attested by the producer AFTER all hardware operations,
 * including bank/cursor/engine completion. If not complete, retain
 * the lease and quarantine rather than pretending to release. */
int pal_pm_client_finish(PAL_PmClient *,int complete);
#endif
