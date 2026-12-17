#ifndef PAL_WIN31_PM_NATIVE_H
#define PAL_WIN31_PM_NATIVE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_pm_client.h"
/* Obtained by the actual independent driver loader from the actual
 * selected Palettium VDD (INT 2F/1684h, ID 000Ah). Selection and
 * endpoint qualification are external; selector zero is invalid.
 * Not a discovery mechanism or proof based on SYSTEM.INI. */
typedef struct PAL_PmEndpoint {
    unsigned short offset,selector;
} PAL_PmEndpoint;
/* Successful ENTER additionally needs a local CPU descriptor
 * observation. Failure is uncertain transport, not server revoke. */
int pal_pm_native_exchange(void *,PAL_PmWords *);
#endif
