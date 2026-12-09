#ifndef PAL_VCTX_ACCESS_H
#define PAL_VCTX_ACCESS_H
/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include "vga_access.h"

/* Diagnostic only: caller set confirmed VGA-compatible BIOS mode 12h,
 * blanked screen, has exclusive real-DOS ownership. Changes palette and
 * registers on purpose; caller restores ordinary text even on failure.
 * ET4K mode requires explicit known capacity (not detection). */
int pal_vctx_access_test(const PAL_VgaPaletteIo *, int et4k,
                          rg_offset capacity, FILE *report);
#endif
