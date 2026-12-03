#ifndef PAL_PLANAR4_H
#define PAL_PLANAR4_H
#include "rgfx.h"

/* VGA-style four one-bit planes. A provider reads/writes a complete byte
 * of ONE plane at a time; no plane or neighboring address may be changed
 * as a side effect. Hardware register ownership is the provider's job.
 * Offsets fit a 64 KiB aperture, no bank extension assumed.
 * Expose logical packed INDEX4 bytes (left pixel in the high nibble)
 * to the existing renderer, not physical plane bytes. */
typedef rg_u8 (*PAL_PlaneRead)(void *, unsigned plane, unsigned address);
typedef void (*PAL_PlaneWrite)(void *, unsigned plane, unsigned address, rg_u8);
typedef struct PAL_Planar4 {
    void *cookie;
    PAL_PlaneRead read_plane;
    PAL_PlaneWrite write_plane;
    rg_offset logical_bytes;
} PAL_Planar4;

/* Mode must already be established and exclusively owned by the caller.
 * Width must be divisible by eight and each plane must fit 64 KiB.
 * State must remain alive and unmodified throughout the device lifetime.
 * This is correctness-first storage translation, not accelerated I/O. */
int pal_planar4_bind(PAL_Planar4 *, RG_Device *, unsigned width,
                     unsigned height, void *cookie, PAL_PlaneRead,
                     PAL_PlaneWrite);
#endif
