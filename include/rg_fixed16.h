#ifndef RG_FIXED16_H
#define RG_FIXED16_H
#include "rg_color.h"
/* Windows-compatible reference palette derived from v0140 public VGA
 * plane order. OS-independent semantic profile, not BIOS defaults.
 * Actual hardware mapping must be programmed by the backend. */
const RG_ColorTable *rg_fixed16_reference_table(void);
#endif
