#ifndef PAL_VGA_BIOS_DATA_H
#define PAL_VGA_BIOS_DATA_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "rgfx.h"

/* Exact video-related BIOS data slices: 0040:0049-0066 and
 * 0040:0084-008A inclusive (little endian). Same byte layout in text
 * and graphics modes. This is opaque captured data, NOT evidence of
 * a particular mode, a whole BDA, firmware state or BIOS emulator. */
typedef struct PAL_VgaBiosData {
    rg_u8 low[30];
    rg_u8 high[7];
} PAL_VgaBiosData;

#endif
