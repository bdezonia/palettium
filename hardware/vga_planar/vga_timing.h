#ifndef PAL_VGA_TIMING_H
#define PAL_VGA_TIMING_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_state.h"

/* Normalized synthetic raster timing, in character clocks horizontally
 * and physical scan lines vertically. Active window begins at (0,0);
 * retrace interval is [v_retrace_start,v_retrace_end), within the
 * non-display part of the frame. A board adapter must qualify timings
 * before supplying a profile. Not pixel-level blanking or IRQ emulation. */
typedef struct PAL_VgaTimingProfile {
    unsigned h_total,h_active,v_total,v_active;
    unsigned v_retrace_start,v_retrace_end;
} PAL_VgaTimingProfile;

typedef struct PAL_VgaTiming {
    const PAL_VgaRegisterState *regs; /* same VM's saved image */
    PAL_VgaTimingProfile profile;
    rg_offset phase; /* elapsed character clocks within one frame */
    unsigned valid;
} PAL_VgaTiming;

/* Ordinary non-interlaced baseline VGA timing only. Caller attests
 * no chipset timing extensions, clock reinterpretation or unusual
 * skew. Returns a normalized polling profile, not exact CRT blank
 * and sync waveforms. No dot clock frequency inferred. */
int pal_vga_timing_vga_profile(const PAL_VgaRegisterState *,PAL_VgaTimingProfile *);

/* Initialize/rebase when timing changes or VM image is replaced.
 * Unknown profile or phase is not silently invented. Profile must
 * remain appropriate to the saved image until the next rebase. */
int pal_vga_timing_init(PAL_VgaTiming *,const PAL_VgaRegisterState *,
                         const PAL_VgaTimingProfile *,rg_offset phase);
void pal_vga_timing_forget(PAL_VgaTiming *);
/* OS-owned time source advances elapsed character clocks, not port
 * reads. Serialized with VM state and port access. Handles arbitrary
 * elapsed intervals (including multiple frames) without overflow.
 * Scheduler chooses pause/run policy and converts its own timebase. */
int pal_vga_timing_advance(PAL_VgaTiming *,rg_offset elapsed);
/* PAL_VgaPortModel.status compatible. Returns bit 0 (outside active
 * display window), bit 3 (vertical retrace); other bits zero by
 * synthetic policy. Pure, no time advancement, same VM active alias
 * only. Existing guest-port path owns AC flip-flop side effect. */
int pal_vga_timing_status(void *,const PAL_VgaRegisterState *,unsigned,rg_u8 *);
#endif
