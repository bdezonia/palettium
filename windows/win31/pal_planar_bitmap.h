#ifndef PAL_PLANAR_BITMAP_H
#define PAL_PLANAR_BITMAP_H
#include "pal_bitmap.h"
#include "rgfx.h"

/* Staged Win16 1-bit x 4-plane DDB adapter. No far dereferences here.
 * Plane significance is logical index bit p; native COLORREF/plane
 * negotiation remains separate. Address layout follows the DDK huge RAM
 * diagram and v0140 public small DDB evidence, not the VGA aperture.
 * Native private layout remains a candidate. */
typedef rg_u8 (*PAL_DDBRead)(void *, PAL_U16, PAL_U16);
typedef void (*PAL_DDBWrite)(void *, PAL_U16, PAL_U16, rg_u8);
typedef struct PAL_PlanarBitmap {
    PAL_U32 base, plane_bytes;
    PAL_U16 width, height, pitch, scans, increment;
    void *cookie;
    PAL_DDBRead read;
    PAL_DDBWrite write;
} PAL_PlanarBitmap;

/* On failure leaves destination unchanged. Only accepts 4x1 memory DDBs.
 * Huge rows must fit a selector and start at offset zero. */
int pal_planar_ddb_prepare(PAL_PlanarBitmap *, const PAL_BITMAP16 *);
int pal_planar_ddb_address(const PAL_PlanarBitmap *, unsigned plane,
                           unsigned row, unsigned byte,
                           PAL_U16 *selector, PAL_U16 *within);
/* Caller owns context and checked selector byte callbacks throughout
 * the device lifetime. Padding is not exposed as logical pixels. */
int pal_planar_ddb_bind(PAL_PlanarBitmap *, RG_Device *,
                       const PAL_BITMAP16 *, void *, PAL_DDBRead, PAL_DDBWrite);
#endif
