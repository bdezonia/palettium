#ifndef PAL_VCTX_QUAL_H
#define PAL_VCTX_QUAL_H
/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include "vga_state.h"
/* Diagnostic only; caller establishes exclusive DOS, checked blanked
 * BIOS mode 12 and enabled KEY for ET4K. No DOS calls in live prefixes. */
int pal_vctx_qual_dac(const PAL_VgaPaletteIo *,FILE *);
int pal_vctx_qual_masks(const PAL_VgaPaletteIo *,FILE *);
int pal_vctx_qual_status(const PAL_VgaPaletteIo *,FILE *);
int pal_vctx_qual_key(const PAL_VgaPaletteIo *,rg_offset,FILE *);
#endif
