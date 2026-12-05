#ifndef PAL_DDI_OBJECTS_H
#define PAL_DDI_OBJECTS_H
#include "pal_objects.h"
#include "pal_display_format.h"

/* Fixed16 profile binding; shared realization lives in pal_objects. */
int pal_ddi_policy_fixed16(PAL_ObjectPolicy *,const RG_ColorModel *);

/* Candidate Win16 DRAWMODE prefix. No FAR pointer use here. */
#pragma pack(push,1)
typedef struct PAL_DDIDrawMode {
    PAL_U16 rop2, background_mode;
    PAL_U32 background, text;
} PAL_DDIDrawMode;
#pragma pack(pop)
int pal_ddi_draw_layout_ok(void);
int pal_ddi_draw_geometry(const PAL_DDIDrawMode *);
int pal_ddi_pen_resolve(const PAL_ObjectPolicy *,RG_PixelFormat,
                           const RG_Pen *,RG_Pen *);
int pal_ddi_brush_resolve(const PAL_ObjectPolicy *,RG_PixelFormat,
                             const RG_Brush *,const PAL_DDIDrawMode *,
                             RG_Brush *);
#endif
