#ifndef PAL_VGA_STATE_H
#define PAL_VGA_STATE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_palette.h"

/* Baseline VGA register + 6-bit DAC image. NOT a complete VM snapshot:
 * excludes VRAM, latches, DAC transfer phase, AC flip-flop, IRQ/status,
 * board-specific extensions and BIOS/OS state. Only use on an explicitly
 * authorized, quiescent, known VGA-compatible board/mode, with clients
 * stopped and access phase normalized by the adapter, or tracked
 * and intentionally discarded via vga_access. No arbitrary state
 * replay or hardware detection. Native diagnostic caller only.
 * Images are from the SAME board, not user-provided timing tables. */
typedef struct PAL_VgaRegisterState {
    rg_u8 misc, feature, seq_index, crtc_index, gc_index, attr_index;
    rg_u8 seq[5], crtc[25], gc[9], attr[21];
    rg_u8 pel_mask, dac[256][3];
    unsigned valid;
} PAL_VgaRegisterState;

/* CRTC/status ports are selected using the CURRENT Misc Output bit 0.
 * Capture leaves original index selectors, AC address/PAS, scanout bit,
 * and register contents intact on success, but normalizes the AC phase
 * to address and DAC to write address 0. Requires sequencer running
 * (SR0 low two bits == 3), ordinary 6-bit VGA DAC. Never touches VRAM.
 * Invalidates output on any failure. */
int pal_vga_register_capture(const PAL_VgaPaletteIo *, PAL_VgaRegisterState *);
/* Restore while blanked, verify documented register/6-bit palette
 * readback, then restore original display enable unless hold_blank.
 * hold_blank keeps SR1 bit 5 set for later memory/extension work.
 * Failure does not imply original hardware is intact; caller must
 * deny grants and recover. Best-effort blank on post-write error.
 * scratch is a distinct caller-owned verification image (no large
 * ring-0 stack allocation). Does not restore VRAM/hidden state
 * or authorize physical access. */
int pal_vga_register_restore(const PAL_VgaPaletteIo *,
                             const PAL_VgaRegisterState *, int hold_blank,
                             PAL_VgaRegisterState *scratch);

/* Index-preserving single register reads, shared with extension inventory.
 * Caller supplies authorized valid port interface and valid index.
 * Attribute read normalizes flip-flop to address at exit. */
rg_u8 pal_vga_index_read(const PAL_VgaPaletteIo *, unsigned port, unsigned index);
rg_u8 pal_vga_attr_read(const PAL_VgaPaletteIo *, unsigned status, unsigned index);
#endif
