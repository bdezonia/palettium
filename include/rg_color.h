#ifndef RG_COLOR_H
#define RG_COLOR_H
/* Color interpretation, independent of raw storage and OS color policy.
 * A model borrows its palette context; it must outlive model use.
 * Palette callbacks operate on physical indices, never logical GDI indices.
 */
#include "rgfx.h"

typedef struct RG_RGBA {
    rg_u8 red, green, blue, alpha;
} RG_RGBA;

typedef int (*RG_ColorLookupFn)(const void *, rg_pixel, RG_RGBA *);
typedef int (*RG_ColorMatchFn)(const void *, const RG_RGBA *, rg_pixel *);
struct RG_ColorModel;
typedef int (*RG_DecodeColorFn)(const struct RG_ColorModel *, rg_pixel, RG_RGBA *);
typedef int (*RG_EncodeColorFn)(const struct RG_ColorModel *, const RG_RGBA *, rg_pixel *);
typedef struct RG_ColorModel {
    RG_PixelFormat format;
    rg_pixel mask;
    RG_DecodeColorFn decode;
    RG_EncodeColorFn encode;
    const void *context;
    RG_ColorLookupFn lookup;
    RG_ColorMatchFn match;
} RG_ColorModel;

/* Indexed formats require both callbacks. Direct formats require neither.
 * Invalid initialization leaves the previous model untouched. */
int rg_color_model_init(RG_ColorModel *, RG_PixelFormat, const void *,
                        RG_ColorLookupFn, RG_ColorMatchFn);
int rg_color_decode(const RG_ColorModel *, rg_pixel, RG_RGBA *);
int rg_color_encode(const RG_ColorModel *, const RG_RGBA *, rg_pixel *);
/* Explicit semantic conversion, even when formats match. Raw copies belong
 * to rg_software_blit/other raw operations. Output unchanged on failure. */
int rg_color_translate(const RG_ColorModel *, const RG_ColorModel *,
                       rg_pixel, rg_pixel *);

/* Small physical palette helper (1..256 entries). No allocation, no default
 * palette, no logical-index tags. Indexed RGB colors are opaque; nearest
 * squared RGB distance with ties resolved by lowest physical index.
 * Larger/segmented palettes (including INDEX16) can supply their own
 * lookup/match callbacks without a large near-memory array. */
typedef struct RG_ColorTable {
    const RG_RGBA *entries;
    unsigned count;
} RG_ColorTable;
int rg_color_model_table(RG_ColorModel *, RG_PixelFormat, const RG_ColorTable *);
#endif
