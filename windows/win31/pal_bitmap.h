#ifndef PAL_BITMAP_H
#define PAL_BITMAP_H
/* Windows 3.x display DDI BITMAP header, not Win32 BITMAP.
 * Historical DDK: first WORD 0 means system-memory bitmap;
 * nonzero means caller supplied the driver's private PDEVICE.
 * Do not dereference bmBits here: it is a segmented far pointer.
 */
#include "pal_pdevice.h"

#pragma pack(push, 1)
typedef struct PAL_BITMAP16 {
    PAL_S16 bmType;
    PAL_S16 bmWidth;
    PAL_S16 bmHeight;
    PAL_S16 bmWidthBytes;
    unsigned char bmPlanes;
    unsigned char bmBitsPixel;
    PAL_U32 bmBits;            /* Win16 FAR address, not a host pointer */
    PAL_U32 bmWidthPlanes;
    PAL_U32 bmlpPDevice;       /* Win16 FAR address, not a host pointer */
    PAL_S16 bmSegmentIndex;
    PAL_S16 bmScanSegment;
    PAL_S16 bmFillBytes;
    PAL_S16 reserved1;
    PAL_S16 reserved2;
} PAL_BITMAP16;
#pragma pack(pop)

#define PAL_BITMAP16_BYTES 32u
#define PAL_TARGET_INVALID 0
#define PAL_TARGET_MEMORY  1
#define PAL_TARGET_SCREEN  2

/* Caller supplies the first word, not an untrusted near pointer cast.
 * Supports single-segment and row-segmented 1/8bpp bitmaps.
 * No pixel access, no mode switching, and no GDI exports occur here. */
int pal_ddi_bitmap_layout_ok(void);
/* Diagnostic reason codes; zero means accepted by the current adapter. */
#define PAL_BMP_OK              0u
#define PAL_BMP_BAD_LAYOUT      1u
#define PAL_BMP_BAD_GEOMETRY    2u
#define PAL_BMP_BAD_FORMAT      3u
#define PAL_BMP_BAD_SELECTOR    4u
#define PAL_BMP_BAD_STRIDE      5u
#define PAL_BMP_TOO_LARGE       6u
#define PAL_BMP_BAD_PLANE_BYTES 7u
#define PAL_BMP_SEGMENT_WRAP    8u
#define PAL_BMP_SEGMENTED       9u /* inconsistent huge layout */
#define PAL_BMP_SELECTOR_WRAP  10u

/* Logical byte stream excludes inter-segment padding. Prepared once per
 * operand; small bitmaps retain their original direct native callbacks. */
typedef struct PAL_BitmapAddress {
    PAL_U32 address;
    PAL_U32 capacity;
    PAL_U32 segment_bytes; /* zero for single segment */
    PAL_U16 increment;
    /* Per-operand logical segment window; never shared between DDI calls. */
    PAL_U32 window_start;
    PAL_U16 window_selector;
} PAL_BitmapAddress;
int pal_ddi_bitmap_address_init(PAL_BitmapAddress *a, const PAL_BITMAP16 *bmp);
/* Requires a successfully initialized address. Updates its private cache. */
int pal_ddi_bitmap_address(PAL_BitmapAddress *a, unsigned long offset,
                           PAL_U16 *selector, PAL_U16 *within);
unsigned pal_ddi_memory_bitmap_reason(const PAL_BITMAP16 *bmp);
int pal_ddi_memory_bitmap_ok(const PAL_BITMAP16 *bmp);
int pal_ddi_target_kind(PAL_U16 first_word,
                        const PAL_BITMAP16 *bmp,
                        const PAL_PDEVICE *pd);

#endif
