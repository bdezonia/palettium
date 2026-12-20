#ifndef PAL_ET4K_STATE_H
#define PAL_ET4K_STATE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "et4k.h"
#include "vga_state.h"
#include "rg_video_store.h"

/* Documented ET4000AX extension inventory, not a complete mode image.
 * Caller must KNOW chip type, have exclusive ownership, confirm
 * extension KEY is enabled, running sequencer, scanout blanked, and AC
 * access normalized.
 * The caller establishes the extension KEY. Context restore may replay
 * the captured scanout fields below while blanked. */
typedef struct ET4K_ExtRegisters {
    rg_u8 crtc32_37[6], seq6_7[2], attr16, bank;
    unsigned valid;
} ET4K_ExtRegisters;

/* ET4000AX CR33 start/cursor address and CR35 vertical bit-10 fields.
 * These affect scanout only. All other extension bits remain guarded. */
unsigned et4k_scanout_mask(unsigned index);
int et4k_restore_context_extensions(const PAL_VgaPaletteIo *,
                                    const ET4K_ExtRegisters *, int key_confirmed);

int et4k_capture_extensions(const PAL_VgaPaletteIo *, ET4K_ExtRegisters *,
                            int key_confirmed);

/* Conservative restore boundary: all inventoried extension fields
 * except 3CD must match the target. Not a complete extension image,
 * capacity probe, or license to replay arbitrary mode/board config.
 * Reads inventory again (KEY/running/blank/normalized AC required).
 * Only writes and verifies saved 3CD if compatible; on failed write,
 * attempts to restore original bank. Caller invalidates bank cache
 * and faults ownership on failure. Run before final AC/DAC phase
 * replay. No extension configuration writes; native test pending. */
int et4k_restore_extension_bank(const PAL_VgaPaletteIo *,
                                 const ET4K_ExtRegisters *, int key_confirmed);

/* Full installed VRAM image for an ALREADY established and validated
 * chain-4 packed INDEX8 A000/64KiB banked mapping on genuine ET4000AX.
 * Not a mode setter, detector, planar/font saver, or ownership guard.
 * Requires known capacity (256/512/1024KiB), screen blanked, no clients,
 * normal VGA mode-0 memory pipeline; register checks are conservative
 * preflight, not proof of board mapping. Store capacity must match.
 * Scratch is caller-owned, 1..65535 bytes, never overlapping storage.
 * Capture/restore retain current real 3CDh value on success AND attempt
 * restore on failure; reconcile software bank cache, invalidate grant
 * externally on failure. Restore rereads the entire image after all
 * writes; store reads must return stable data. Capture relies on the
 * caller-confirmed capacity, mapping and exact aperture read semantics.
 * Memory reads alter VGA latches; these are not saved here.
 * Failure may leave partial backing/physical data. No mode/clock writes. */
int et4k_capture_vram(ET4K_State *, const RG_VideoStore *,
                      rg_u8 *scratch, unsigned scratch_bytes);
int et4k_restore_vram(ET4K_State *, const RG_VideoStore *,
                      rg_u8 *scratch, unsigned scratch_bytes);

#endif
