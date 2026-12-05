#ifndef PAL_OBJECTS_H
#define PAL_OBJECTS_H
/* DDK Win3.x GDI logical objects, NOT the SDK LOGBRUSH layout.
 * The display DDI's logical brush has a fourth lbBkColor DWORD and
 * must be exactly 12 bytes. Host/Win16 layout checked by tests.
 */
#include "pal_pdevice.h"
#include "rg_objects.h"
#pragma pack(push, 1)
typedef struct PAL_LogicalPen {
    PAL_U16 style;
    PAL_POINT16 width;
    PAL_U32 color;
} PAL_LogicalPen;
typedef struct PAL_LogicalBrush {
    PAL_U16 style;
    PAL_U32 color;
    PAL_U16 hatch;
    PAL_U32 background;
} PAL_LogicalBrush;
typedef struct PAL_Rect16 {
    PAL_S16 left, top, right, bottom;
} PAL_Rect16;
#pragma pack(pop)

int pal_object_layout_ok(void);
/* DDK hatch background may be a literal physical index (0..255) or
 * 0xFF00iiii, a GDI logical palette index requiring translation. */
int pal_object_background(const RG_Palette *palette, PAL_U32 specified,
                          unsigned *physical);
/* Convert a realized INDEX8 object color to a native monochrome bit.
 * Unlike a color-bitmap transfer, solid pen/brush colors are independent
 * of the current DRAWMODE background. */
int pal_object_mono_color(const RG_Palette *palette, unsigned physical,
                          unsigned *bit);
/* Win16 logical RGB solid brushes retain their requested color in the
 * otherwise unused first tile word; zero means a raw/indexed solid.
 * The private object remains pointer-free and the wire size is unchanged. */
#define PAL_SOLID_RGB_TAG 0x01000000UL
int pal_object_mono_brush(const RG_Palette *palette, RG_Brush *brush);
/* Shared ordered RGB solid dither (used by all indexed profiles).
 * Caller passes a private mutable copy. False for an untagged solid. */
int pal_object_rgb_dither(RG_Brush *brush);
typedef int (*PAL_ObjectMonoFn)(const void *,rg_pixel,unsigned *);
int pal_object_palette_mono(const void *,rg_pixel,unsigned *);
/* Transform a private near copy of a cached DDB tile, not a cached
 * object. If a color policy fails, discard the mutable copy. */
int pal_object_resolve_tile(RG_Brush *,RG_PixelFormat,RG_PixelFormat,
    rg_pixel,rg_pixel,PAL_ObjectMonoFn,const void *);
/* Policy is the only dependency on a display's color interpretation.
 * Borrowed context and callbacks must remain valid throughout use.
 * All geometry, cached objects, tiles and dithering use one mechanism. */
typedef int (*PAL_ObjectMapFn)(const void *,PAL_U32,rg_pixel *);
typedef int (*PAL_ObjectColorInfoFn)(const void *,PAL_U32,int,rg_pixel *,rg_pixel *);
typedef struct PAL_ObjectPolicy {
    RG_PixelFormat format;
    const void *context;
    PAL_ObjectColorInfoFn color_info;
    PAL_ObjectMapFn background, logical_index;
    PAL_ObjectMonoFn mono;
} PAL_ObjectPolicy;
int pal_ddi_policy_index8(PAL_ObjectPolicy *,const RG_Palette *);
int pal_ddi_policy_valid(const PAL_ObjectPolicy *);
int pal_ddi_color_info(const PAL_ObjectPolicy *,RG_PixelFormat,PAL_U32,
                       int,rg_pixel *,rg_pixel *);

int pal_ddi_pen_realize(const PAL_ObjectPolicy *,const PAL_LogicalPen *,RG_Pen *);
int pal_ddi_brush_realize(const PAL_ObjectPolicy *,const PAL_LogicalBrush *,
                             unsigned,unsigned,RG_Brush *);
/* Win16 DRAWMODE prefix. FAR bounds remain the entry wrapper's job. */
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
/* Private mutable copy: a failure may discard it. The copying form
 * above is atomic for staged callers that own the original cache. */
int pal_ddi_brush_resolve_inplace(const PAL_ObjectPolicy *,RG_PixelFormat,
    RG_Brush *,const PAL_DDIDrawMode *);
int pal_ddi_draw_colors(RG_PixelFormat,const PAL_DDIDrawMode *,
                        rg_pixel *,rg_pixel *);
/* DIB table WORDs: logical-index values except the documented
 * monochrome 0000/FFFF sentinels. No FAR memory access. */
int pal_ddi_dib_color(const PAL_ObjectPolicy *,RG_PixelFormat,PAL_U16,rg_pixel *);
int pal_ddi_text_colors(RG_PixelFormat,RG_PixelFormat,const PAL_DDIDrawMode *,
                        rg_pixel *,rg_pixel *);
#endif
