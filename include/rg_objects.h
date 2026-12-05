#ifndef RG_OBJECTS_H
#define RG_OBJECTS_H
/* Raw physical pen/brush objects with 32-bit colors.
 * Pointer-free private Win16 layout; owned full-width raw tiles. */
#include "rg_palette.h"
#include <limits.h>
#if ULONG_MAX == 0xffffffffUL
typedef unsigned long RG_PhysicalColor;
#elif UINT_MAX == 0xffffffffUL
typedef unsigned int RG_PhysicalColor;
#else
#error No supported 32-bit physical color type
#endif

#define RG_PEN_SIGNATURE 0x504Eu
#define RG_BRUSH_SIGNATURE 0x4252u
#define RG_PEN_SOLID 0u
#define RG_PEN_NULL 5u
#define RG_PEN_INSIDEFRAME 6u
#define RG_BRUSH_SOLID 0u
#define RG_BRUSH_HOLLOW 1u
#define RG_BRUSH_HATCHED 2u
#define RG_BRUSH_PATTERN 3u

typedef struct RG_Pen {
    unsigned short signature;
    unsigned short style;
    RG_PhysicalColor color;
    unsigned short width;
    unsigned short reserved;
} RG_Pen;

typedef struct RG_Brush {
    unsigned short signature;
    unsigned short style;
    RG_PhysicalColor foreground;
    RG_PhysicalColor background;
    unsigned short hatch;
    unsigned short phase_x;
    unsigned short phase_y;
    unsigned short pattern_depth; /* storage bits per pixel */
    RG_PhysicalColor tile[64]; /* owned 8x8 pixels, row major */
} RG_Brush;

/* Raw destination-format pixel constructors; no implicit conversion. */
int rg_pen_realize_physical(RG_PixelFormat format, unsigned style, int width,
                            rg_pixel color, RG_Pen *out);
int rg_brush_realize_physical(RG_PixelFormat format, unsigned style,
                              rg_pixel foreground, rg_pixel background,
                              unsigned hatch, unsigned phase_x,
                              unsigned phase_y, RG_Brush *out);
int rg_pen_valid_for_format(const RG_Pen *pen, RG_PixelFormat format);
int rg_brush_valid_for_format(const RG_Brush *brush, RG_PixelFormat format);
/* Logical colors: Win3.x RGB COLORREF or 0xFF00iiii index. Unsupported
 * styled/wide pens are reduced to nominal solid, 1px GDI pens; null
 * pens stay null. Device fonts and device bitmaps are not implemented. */
int rg_pen_realize(const RG_Palette *palette, unsigned style, int width,
                   rg_pixel logical_color, RG_Pen *out);
int rg_brush_realize(const RG_Palette *palette, unsigned style,
                     rg_pixel logical_foreground, unsigned physical_background,
                     unsigned hatch, unsigned phase_x, unsigned phase_y,
                     RG_Brush *out);
/* Physical tiles are already translated to the destination representation. */
int rg_brush_realize_pattern_physical(RG_PixelFormat format,
                                      const rg_pixel *tile,
                                      unsigned phase_x, unsigned phase_y, RG_Brush *out);
/* Capture an already bound 8x8 bitmap. No pointer-decoding or color
 * conversion; the returned tile owns the source's physical pixels. */
int rg_brush_capture_pattern(RG_Device *,unsigned,unsigned,RG_Brush *);
/* Legacy Win16 byte tile constructor; adapter resolves mono masks. */
int rg_brush_realize_pattern(unsigned depth, const rg_u8 *tile,
                             unsigned phase_x, unsigned phase_y, RG_Brush *out);
/* Pattern address remains anchored to absolute device coordinates. */
#define RG_BRUSH_TILE_AT(b,x,y) ((b)->tile[(((unsigned)(y)+(b)->phase_y)&7u)*8u+ \
                                      (((unsigned)(x)+(b)->phase_x)&7u)])
rg_pixel rg_brush_pattern_pixel(const RG_Brush *brush, int x, int y);
int rg_pen_valid(const RG_Pen *pen);
int rg_brush_valid(const RG_Brush *brush);
/* Return whether a hatch pixel is foreground, using absolute device coords.
 * All six Win3.x standard hatches repeat every 8 pixels. */
int rg_brush_hatch_foreground(const RG_Brush *brush, int x, int y);
#endif
