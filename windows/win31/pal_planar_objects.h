#ifndef PAL_PLANAR_OBJECTS_H
#define PAL_PLANAR_OBJECTS_H
#include "pal_objects.h"
#include "pal_display_format.h"

/* Only first 12 bytes of Win3.x DRAWMODE. Caller must safely copy the
 * needed prefix from the native range; no far pointer use here. */
#pragma pack(push,1)
typedef struct PAL_PlanarDrawMode {
    PAL_U16 rop2, background_mode;
    PAL_U32 background, text;
} PAL_PlanarDrawMode;
#pragma pack(pop)
int pal_planar_draw_layout_ok(void);
int pal_planar_draw_geometry(const PAL_PlanarDrawMode *);

/* Cached objects use display INDEX4 physical indices, even when later
 * drawn on mono DDBs. Literal RGB only; no dynamic palette tags.
 * Use the shared pointer-free object sizes/layouts. */
int pal_planar_pen_realize(const RG_ColorModel *,const PAL_LogicalPen *,RG_Pen *);
int pal_planar_brush_realize(const RG_ColorModel *,const PAL_LogicalBrush *,
                             unsigned,unsigned,RG_Brush *);
int pal_planar_pen_resolve(const RG_ColorModel *,RG_PixelFormat,
                           const RG_Pen *,RG_Pen *);
int pal_planar_brush_resolve(const RG_ColorModel *,RG_PixelFormat,
                             const RG_Brush *,const PAL_PlanarDrawMode *,
                             RG_Brush *);
/* Resolution is transactional and does not mutate a cached object.
 * Mono tiles expand using DRAWMODE: 0=text, 1=background. On mono
 * destinations the candidate mono physical colors are 0,1 (15 also
 * accepted as white); display-color tiles reduce by nearest B/W.
 * This is not the source-background equality rule for color->mono blits. */
#endif
