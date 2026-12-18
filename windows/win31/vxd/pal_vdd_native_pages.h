#ifndef PAL_WIN31_VDD_NATIVE_PAGES_H
#define PAL_WIN31_VDD_NATIVE_PAGES_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vmm_native.h"
/* Same fixed zero PG_SYS provider as the actual PALMEM probe, with
 * checked native size/address readback before exposing private bytes.
 * Malformed nonzero lease is retained for the normal release path. */
extern const PAL_Win31PageServices pal_win31_vdd_native_pages;
#endif
