#ifndef PAL_DDI_OBJECTS_H
#define PAL_DDI_OBJECTS_H
#include "pal_objects.h"
#include "pal_display_format.h"

/* Fixed16 profile binding; shared realization lives in pal_objects. */
int pal_ddi_policy_fixed16(PAL_ObjectPolicy *,const RG_ColorModel *);

#endif
