#ifndef PAL_DISPLAY_FORMAT_H
#define PAL_DISPLAY_FORMAT_H
#include "pal_pdevice.h"
#include "rg_color.h"

/* Staged OS adapter policy (not hardware detection or activation).
 * DDI wire depth/planes are independent of the renderer's logical format.
 * In particular 4 VGA planes are exposed internally as packed INDEX4. */
typedef enum PAL_DisplayProfile {
    PAL_DISPLAY_INDEX8=1,
    PAL_DISPLAY_PLANAR16
} PAL_DisplayProfile;

typedef struct PAL_DisplayFormat {
    RG_PixelFormat renderer_format;
    unsigned ddi_bits_pixel, ddi_planes;
    unsigned color_count;
    unsigned system_palette;
} PAL_DisplayFormat;

const PAL_DisplayFormat *pal_display_format(PAL_DisplayProfile);
/* Candidate ONLY; never used by live Enable until DDB/object/color and
 * hardware lifecycle are implemented. Unknown profile leaves out unchanged. */
int pal_display_candidate(PAL_GDIINFO *out, PAL_DisplayProfile profile,
                          unsigned width,unsigned height,unsigned pdevice_bytes);

/* Color interpretation for a fixed 16-color target. The provider supplies
 * the actual logical-color-to-RGB table in physical index order; the
 * matching color model borrows this table and the entries. Do not assume
 * 16-color BIOS defaults equal the Windows logical system palette. */
int pal_fixed16_model(RG_ColorModel *,const RG_ColorTable *);
/* Literal Win16 0x00BBGGRR -> internal raw INDEX4, canonical RGB.
 * Reject dynamic palette tags. Reverse is internal index -> RGB.
 * Neither function defines the native planar physical-color wire DWORD. */
int pal_fixed16_to_pixel(const RG_ColorModel *,rg_pixel rgb,
                         rg_pixel *logical,rg_pixel *physical);
int pal_fixed16_from_pixel(const RG_ColorModel *,rg_pixel physical,
                           rg_pixel *logical);
/* Observed VGA.DRV public plane-bit order, not BIOS mode-12 DAC order.
 * This immutable table is a candidate native target; hardware must be
 * explicitly programmed to match. */
const RG_ColorTable *pal_vga_reference_table(void);

/* Palettium's own proposed Win16 PCOLOR wire contract: a zero-extended
 * raw INDEX4 nibble. The DDK leaves PCOLOR representation to the driver.
 * Forward (physical nonnull) takes literal RGB; reverse takes PCOLOR.
 * Failure leaves outputs unchanged; no dynamic palette tags. */
int pal_fixed16_ddi_color_info(const RG_ColorModel *,PAL_U32 input,
                               PAL_U32 *physical,PAL_U32 *logical);
/* Unmarshal the two physical DWORDs of a DRAWMODE after the Win16
 * boundary has checked the far range. Neither is a logical COLORREF. */
int pal_fixed16_draw_colors(PAL_U32 background,PAL_U32 text,
                             rg_pixel *bg,rg_pixel *fg);
#endif
