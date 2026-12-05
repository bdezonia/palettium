#ifndef PAL_DDI_OUTPUT_H
#define PAL_DDI_OUTPUT_H
#include "pal_pdevice.h"
#include "rg_gdi_output.h"

/* Validated Win16 POINT array (FAR in the native large data model).
 * Objects are already resolved to destination colors. Optional exclusion
 * callback receives operation bounds and clip before any pixel writes. */
typedef void (*PAL_OutputExcludeFn)(RG_Device *,long,long,long,long,
                                    const RG_Rect *);
int pal_ddi_output_resolved(RG_Device *,unsigned,unsigned,const PAL_POINT16 *,
    const RG_Rect *,const RG_Pen *,const RG_Brush *,unsigned,unsigned,
    PAL_OutputExcludeFn);
#endif
