#include <stddef.h>
#include "pal_bitmap.h"

int pal_ddi_bitmap_layout_ok(void)
{
    return sizeof(PAL_BITMAP16) == PAL_BITMAP16_BYTES &&
           offsetof(PAL_BITMAP16, bmType) == 0u &&
           offsetof(PAL_BITMAP16, bmWidthBytes) == 6u &&
           offsetof(PAL_BITMAP16, bmPlanes) == 8u &&
           offsetof(PAL_BITMAP16, bmBitsPixel) == 9u &&
           offsetof(PAL_BITMAP16, bmBits) == 10u &&
           offsetof(PAL_BITMAP16, bmWidthPlanes) == 14u &&
           offsetof(PAL_BITMAP16, bmlpPDevice) == 18u &&
           offsetof(PAL_BITMAP16, bmScanSegment) == 24u &&
           offsetof(PAL_BITMAP16, reserved2) == 30u;
}

unsigned pal_ddi_memory_bitmap_reason(const PAL_BITMAP16 *bmp)
{
    unsigned long total, row;
    if (!bmp || !pal_ddi_bitmap_layout_ok()) return PAL_BMP_BAD_LAYOUT;
    if (bmp->bmType != 0 || bmp->bmWidth <= 0 || bmp->bmHeight <= 0 ||
        bmp->bmWidthBytes <= 0) return PAL_BMP_BAD_GEOMETRY;
    if (bmp->bmPlanes != 1 ||
        (bmp->bmBitsPixel != 1 && bmp->bmBitsPixel != 8))
        return PAL_BMP_BAD_FORMAT;
    if ((bmp->bmBits >> 16) < 4UL) return PAL_BMP_BAD_SELECTOR;
    row = ((unsigned long)(unsigned)bmp->bmWidth *
           (unsigned long)bmp->bmBitsPixel + 7UL) / 8UL;
    if ((unsigned long)(unsigned)bmp->bmWidthBytes < row)
        return PAL_BMP_BAD_STRIDE;
    total = (unsigned long)(unsigned)bmp->bmHeight *
            (unsigned long)(unsigned)bmp->bmWidthBytes;
    /* Preserve the v0097 acceptance predicate exactly. Report the first
     * failing condition, not a claim about the validity of a huge DDB. */
    if (total > 65535UL) return PAL_BMP_TOO_LARGE;
    if (bmp->bmWidthPlanes != total) return PAL_BMP_BAD_PLANE_BYTES;
    if ((bmp->bmBits & 65535UL) + total > 65536UL)
        return PAL_BMP_SEGMENT_WRAP;
    if (bmp->bmSegmentIndex != 0) return PAL_BMP_SEGMENTED;
    return PAL_BMP_OK;
}

int pal_ddi_memory_bitmap_ok(const PAL_BITMAP16 *bmp)
{
    return pal_ddi_memory_bitmap_reason(bmp) == PAL_BMP_OK;
}

int pal_ddi_target_kind(PAL_U16 first_word,
                        const PAL_BITMAP16 *bmp,
                        const PAL_PDEVICE *pd)
{
    if (first_word == 0u)
        return pal_ddi_memory_bitmap_ok(bmp) ? PAL_TARGET_MEMORY :
                                                PAL_TARGET_INVALID;
    if (!pd || pd->type != first_word || !pal_pd_valid(pd))
        return PAL_TARGET_INVALID;
    return PAL_TARGET_SCREEN;
}
