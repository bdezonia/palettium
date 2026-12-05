#ifndef PAL_DDI_OBJECTS_H
#define PAL_DDI_OBJECTS_H
#include "pal_objects.h"
#include "pal_display_format.h"

/* Policy is the only dependency on a display's color interpretation.
 * Borrowed context and callbacks must remain valid throughout use.
 * All geometry, cached objects, tiles and dithering use one mechanism. */
typedef int (*PAL_ObjectMapFn)(const void *,PAL_U32,rg_pixel *);
typedef struct PAL_ObjectPolicy {
    RG_PixelFormat format;
    const void *context;
    PAL_ObjectMapFn foreground, background;
    PAL_ObjectMonoFn mono;
} PAL_ObjectPolicy;
int pal_ddi_policy_index8(PAL_ObjectPolicy *,const RG_Palette *);
int pal_ddi_policy_fixed16(PAL_ObjectPolicy *,const RG_ColorModel *);
int pal_ddi_policy_valid(const PAL_ObjectPolicy *);

/* Candidate Win16 DRAWMODE prefix. No FAR pointer use here. */
#pragma pack(push,1)
typedef struct PAL_DDIDrawMode {
    PAL_U16 rop2, background_mode;
    PAL_U32 background, text;
} PAL_DDIDrawMode;
#pragma pack(pop)
int pal_ddi_draw_layout_ok(void);
int pal_ddi_draw_geometry(const PAL_DDIDrawMode *);
int pal_ddi_pen_realize(const PAL_ObjectPolicy *,const PAL_LogicalPen *,RG_Pen *);
int pal_ddi_brush_realize(const PAL_ObjectPolicy *,const PAL_LogicalBrush *,
                             unsigned,unsigned,RG_Brush *);
int pal_ddi_pen_resolve(const PAL_ObjectPolicy *,RG_PixelFormat,
                           const RG_Pen *,RG_Pen *);
int pal_ddi_brush_resolve(const PAL_ObjectPolicy *,RG_PixelFormat,
                             const RG_Brush *,const PAL_DDIDrawMode *,
                             RG_Brush *);
#endif
