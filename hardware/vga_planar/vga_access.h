#ifndef PAL_VGA_ACCESS_H
#define PAL_VGA_ACCESS_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_state.h"

/* Per-client shadow of hidden AC/DAC access state, NOT register or
 * aperture emulation. Valid only for ordinary six-bit VGA DAC and
 * standard byte accesses. All accepted guest I/O must be observed
 * in bus order, including BIOS/IRQ traffic. Never observe internal
 * snapshot/restore or another client's I/O as guest traffic.
 * Adapter serializes events and revokes grants before capture.
 * On lost events, unsupported access or reset with unknown effects,
 * invalidate: do NOT guess the hidden state from ordinary registers. */
#define PAL_VGA_KNOWN_MISC  1u
#define PAL_VGA_KNOWN_INDEX 2u
#define PAL_VGA_KNOWN_AC    4u
#define PAL_VGA_KNOWN_DAC   8u
#define PAL_VGA_KNOWN_ALL  15u

typedef struct PAL_VgaAccessState {
    unsigned known;
    rg_u8 color_io, attr_index, attr_data;
    rg_u8 dac_read, dac_index, dac_component;
    rg_u8 pending[2]; /* uncompleted red/green writes, low six bits */
} PAL_VgaAccessState;

void pal_vga_access_invalidate(PAL_VgaAccessState *);
/* Seed ONLY after actual, verified normalized AC address phase and
 * DAC write address 0 (e.g. successful vga_register_capture/restore).
 * No implicit hardware access. */
int pal_vga_access_seed(PAL_VgaAccessState *, const PAL_VgaRegisterState *);
/* One completed byte transaction. write=0 means returned read value;
 * nonzero means written value. Other ports ignored, except misc/status.
 * An OS adapter must separately split verified word I/O or invalidate
 * on unsupported/missing events, and handle chipset/hidden-DAC modes. */
void pal_vga_access_observe(PAL_VgaAccessState *, unsigned port,
                            int write, rg_u8 value);
int pal_vga_access_ready(const PAL_VgaAccessState *);

/* Experimental tracked capture, preserves the shadow but normalizes
 * physical phases via register capture. Checks observable selectors
 * and DAC direction first; cannot read physical component/AC phase.
 * Requires known compatible DAC semantics and exclusive quiet owner.
 * Failure: do not grant access. No VRAM/latch access. */
int pal_vga_access_capture(const PAL_VgaPaletteIo *,
                           const PAL_VgaAccessState *, PAL_VgaRegisterState *);
/* After verified SAME-board register/palette/extension/memory replay
 * with screen held blank, restore partial DAC transaction and AC phase.
 * The shadow is immutable. Read replay compares consumed components
 * against the saved palette. Write replay uses tracked pending prefix,
 * not the palette snapshot (which may not expose uncommitted writes).
 * Cannot read back the hidden phase without disturbing it. Native
 * qualification required; never treat this alone as a complete grant.
 * No further AC/DAC access allowed before guest resumes. */
int pal_vga_access_replay(const PAL_VgaPaletteIo *,
                          const PAL_VgaAccessState *, const PAL_VgaRegisterState *);

#endif
