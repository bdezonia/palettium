#ifndef PAL_VGA_PLANES_H
#define PAL_VGA_PLANES_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_state.h"
#include "rg_video_store.h"

#define PAL_VGA_PLANE_BYTES 65536UL
#define PAL_VGA_MEMORY_BYTES (4UL * PAL_VGA_PLANE_BYTES)

/* Base VGA and banked sequential plane layouts. These
 * callbacks access A000 offsets through the actual VGA CPU mapping,
 * not packed surface offsets. Return nonzero only for complete
 * synchronous transfers, 1..65535 bytes, no extra aperture access.
 * Writes must NOT perform an implicit read of video memory (latches).
 * Caller explicitly owns/mapped this aperture and serialized access. */
typedef struct PAL_VgaPlaneIo {
    PAL_VgaPaletteIo ports;
    int (*read)(void *, unsigned, rg_u8 *, unsigned);
    int (*write)(void *, unsigned, const rg_u8 *, unsigned);
} PAL_VgaPlaneIo;

typedef struct PAL_VgaLatchImage {
    rg_u8 bytes[4]; /* one per plane, read-map order */
    unsigned valid;
} PAL_VgaLatchImage;

/* Capture needs authoritative ORIGINAL contents of all four planes at
 * this address BEFORE any hardware reads. Caller obtains them by prior
 * reserved-scratch policy or exact virtualization/shadow tracking.
 * No free offscreen location is assumed, and reading the location to
 * discover its old contents would already destroy the old latches. */
typedef struct PAL_VgaLatchScratch {
    rg_offset address;
    rg_u8 original[4];
} PAL_VgaLatchScratch;

/* Capture/restore ALL four physical planes, plane-major canonical
 * storage: plane * 65536 + address, exact 256KiB backing. No mode
 * setting, BIOS, DAC, CRTC, clock, extension or bank changes. Requires
 * confirmed base-VGA sequential mapping capability (not arbitrary
 * SVGA), running sequencer, RAM enabled, screen already blanked.
 * Uses temporary verified A000 64KiB read/write-mode-0 organization,
 * then restores original mapping registers and index selectors.
 * Buffer and backing disjoint; capture scratch 1..65535, restore
 * scratch 2..65535 (two parts for verification). Backing immutable
 * during restore; verification follows all plane writes.
 *
 * Capture may pass BOTH latch arguments NULL for memory-only copy
 * (changes latches, NOT a full saved context). With latch capture,
 * the scratch location is temporarily overwritten and restored;
 * latches are invalidated on any error. Restore may pass latch image
 * NULL for memory-only replay; otherwise use a valid image and a
 * safe scratch address (original target bytes read from backing).
 * Latch replay is deliberately LAST memory operation: final mode-0
 * scratch repair has no aperture readback, since that changes latches.
 * Qualified on 86Box IBM VGA by PALVCTX v0206; banked layouts and
 * other hardware/callbacks need their own native qualification.
 *
 * Any failure invalidates the operation, may leave partial memory/
 * altered latch or mapping state despite best-effort cleanup. Caller
 * must not grant access until verified recovery. No production caller. */
int pal_vga_capture_planes(const PAL_VgaPlaneIo *, const RG_VideoStore *,
                           rg_u8 *buf, unsigned bytes,
                           const PAL_VgaLatchScratch *, PAL_VgaLatchImage *);
int pal_vga_restore_planes(const PAL_VgaPlaneIo *, const RG_VideoStore *,
                           rg_u8 *buf, unsigned bytes,
                           rg_offset latch_address, const PAL_VgaLatchImage *);

/* Optional extension of the SAME plane algorithm: 1..16 sequential
 * 64KiB windows per plane. Caller knows the physical mapping and
 * retains the original bank selector(s) before entry. select changes
 * both read/write window to page, verifies it, and performs NO
 * aperture access. finish restores original selectors, verifies them,
 * and is called after attempted temporary VGA mapping/transfer
 * (before VGA mapping cleanup), even on failure. No clock/other
 * configuration changes or aperture accesses in either callback.
 * Canonical backing is plane * (pages * 65536) + plane address;
 * latch scratch address is relative to a whole plane (NOT window).
 * NULL banks is the original, unbanked exactly 256KiB API. */
typedef struct PAL_VgaPlaneBanks {
    void *cookie;
    unsigned pages;
    int (*select)(void *, unsigned page);
    int (*finish)(void *);
} PAL_VgaPlaneBanks;

int pal_vga_capture_banked_planes(const PAL_VgaPlaneIo *,
                                  const PAL_VgaPlaneBanks *,
                                  const RG_VideoStore *, rg_u8 *, unsigned,
                                  const PAL_VgaLatchScratch *, PAL_VgaLatchImage *);
int pal_vga_restore_banked_planes(const PAL_VgaPlaneIo *,
                                  const PAL_VgaPlaneBanks *,
                                  const RG_VideoStore *, rg_u8 *, unsigned,
                                  rg_offset, const PAL_VgaLatchImage *);

/* Live latch snapshot, with all aliases fenced and a known exact
 * scratch row. Uses the existing dump/replay algorithm, no backing
 * copy. Temporarily blanks and restores the checked clock byte;
 * restores all mapping fields/banks/selectors and exact VRAM/latches.
 * Never reads the aperture before the mode-1 dump. Any attempted
 * failure is terminal; no guest access until recovery. */
int pal_vga_snapshot_banked_latches(const PAL_VgaPlaneIo *,
                     const PAL_VgaPlaneBanks *,const PAL_VgaLatchScratch *,
                     PAL_VgaLatchImage *);

#endif
