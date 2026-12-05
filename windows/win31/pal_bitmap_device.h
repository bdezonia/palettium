#ifndef PAL_BITMAP_DEVICE_H
#define PAL_BITMAP_DEVICE_H
/* Win3.x memory BITMAP -> generic RG_Device adapter. The Windows 16-bit
 * segment:offset is NOT a host pointer. Callers supply checked byte I/O
 * for logical byte offsets (padding excluded); this module never assumes
 * a flat address. */
#include "pal_bitmap.h"
#include "rgfx.h"

/* Selector byte callbacks shared by packed and planar DDB providers. */
typedef rg_u8 (*PAL_DDBRead)(void *, PAL_U16, PAL_U16);
typedef void (*PAL_DDBWrite)(void *, PAL_U16, PAL_U16, rg_u8);

int pal_ddi_bitmap_device(RG_Device *device, const PAL_BITMAP16 *bitmap,
                          RG_VramOps bytes, void *context);

#endif
