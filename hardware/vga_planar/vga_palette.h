#ifndef PAL_VGA_PALETTE_H
#define PAL_VGA_PALETTE_H
#include "rg_color.h"

/* Generic VGA 6-bit DAC and attribute palette, standard planar mode.
 * Platform supplies serialized I/O, must exclusively own established
 * graphics mode and restore it on failure. Never probes hardware or
 * performs mode changes; no Win16 selectors or chipset assumptions. */
typedef struct PAL_VgaPaletteIo {
    void *cookie;
    rg_u8 (*in_port)(void *,unsigned);
    void (*out_port)(void *,unsigned,rg_u8);
} PAL_VgaPaletteIo;
typedef struct PAL_VgaPaletteState {
    rg_u8 mode,plane_enable,color_select,pixel_mask;
    rg_u8 attribute[16];
    rg_u8 dac[16][3];
} PAL_VgaPaletteState;

/* Return 1 for exact verified identity mapping and 6-bit DAC RGB.
 * 0 for bad argument or wrong mode before DAC programming, -1 for
 * readback mismatch after programming. Re-enable video on all paths
 * after AC access. Readback populated after programming; otherwise
 * unchanged. Does not restore old palette (mode owner must do so).
 * The six-bit VGA DAC quantizes each component by truncation. */
int pal_vga_palette_program(const PAL_VgaPaletteIo *,const RG_ColorTable *,
                            PAL_VgaPaletteState *);
/* Snapshot and verify the same mapping after additional drawing/BIOS
 * operations. Only call in an exclusively owned standard planar mode.
 * Returns 1 if matched, 0 bad arguments, -1 for mismatch. */
int pal_vga_palette_verify(const PAL_VgaPaletteIo *,const RG_ColorTable *,
                           PAL_VgaPaletteState *);
#endif
