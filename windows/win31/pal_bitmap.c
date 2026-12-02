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
    unsigned long total, row, payload, segments, increment, scans;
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
    if (bmp->bmWidthPlanes != total) return PAL_BMP_BAD_PLANE_BYTES;
    if (bmp->bmSegmentIndex == 0) {
        if (total > 65536UL) return PAL_BMP_TOO_LARGE;
        if ((bmp->bmBits & 65535UL) + total > 65536UL)
            return PAL_BMP_SEGMENT_WRAP;
        return PAL_BMP_OK;
    }
    /* DDK BITMAP: complete rows in each segment; padding is not part of
     * bmWidthPlanes. The Win16 selector array starts at offset zero.
     * Conservatively refuse other huge layouts until documented/observed.
     * GDI supplies the selectors and owns the storage throughout the DDI. */
    increment = (PAL_U16)bmp->bmSegmentIndex;
    scans = (PAL_U16)bmp->bmScanSegment;
    payload = scans * (unsigned long)(PAL_U16)bmp->bmWidthBytes;
    if (total <= 65536UL || (bmp->bmBits & 65535UL) != 0UL ||
        !scans || scans >= (PAL_U16)bmp->bmHeight ||
        !payload || payload > 65536UL ||
        (PAL_U16)bmp->bmFillBytes != 65536UL - payload ||
        (increment & 7UL) != 0UL)
        return PAL_BMP_SEGMENTED;
    segments = ((unsigned long)(PAL_U16)bmp->bmHeight - 1UL) / scans;
    if (segments > (65535UL - (bmp->bmBits >> 16)) / increment)
        return PAL_BMP_SELECTOR_WRAP;
    return PAL_BMP_OK;
}

int pal_ddi_memory_bitmap_ok(const PAL_BITMAP16 *bmp)
{
    return pal_ddi_memory_bitmap_reason(bmp) == PAL_BMP_OK;
}

int pal_ddi_bitmap_address_init(PAL_BitmapAddress *a, const PAL_BITMAP16 *bmp)
{
    if (!a || !pal_ddi_memory_bitmap_ok(bmp)) return 0;
    a->address = bmp->bmBits;
    a->capacity = bmp->bmWidthPlanes;
    a->increment = (PAL_U16)bmp->bmSegmentIndex;
    a->segment_bytes = a->increment ?
        (PAL_U32)(PAL_U16)bmp->bmScanSegment * (PAL_U16)bmp->bmWidthBytes : 0;
    a->window_start = 0;
    a->window_selector = (PAL_U16)(a->address >> 16);
    return 1;
}

int pal_ddi_bitmap_address(PAL_BitmapAddress *a, unsigned long offset,
                           PAL_U16 *selector, PAL_U16 *within)
{
    unsigned long seg, off;
    if (!a || !selector || !within || offset >= a->capacity) return 0;
    seg = a->address >> 16;
    off = a->address & 65535UL;
    if (a->segment_bytes) {
        /* The validated huge layout has zero base offset. Unsigned
         * subtraction also detects jumps backwards before this window.
         * Compute a quotient only on a miss, never per sequential byte. */
        off = offset - a->window_start;
        if (off >= a->segment_bytes) {
            unsigned long index = offset / a->segment_bytes;
            seg += index * a->increment;
            if (seg > 65535UL) return 0;
            a->window_start = index * a->segment_bytes;
            a->window_selector = (PAL_U16)seg;
            off = offset - a->window_start;
        }
        seg = a->window_selector;
    } else off += offset;
    if (seg > 65535UL || off > 65535UL) return 0;
    *selector = (PAL_U16)seg;
    *within = (PAL_U16)off;
    return 1;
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
