#ifndef PAL_VGA_CONTEXT_H
#define PAL_VGA_CONTEXT_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_access.h"
#include "vga_planes.h"

/* Authoritative scratch bookkeeping, NOT a VGA pipeline emulator.
 * Exact resolved plane address and affected-plane mask must come
 * from the platform/chipset access path. Unknown addresses/aliases
 * or unobserved writes require forget, not a guessed offscreen byte. */
typedef struct PAL_VgaScratchShadow {
    rg_offset address;
    rg_u8 bytes[4];
    unsigned known;
} PAL_VgaScratchShadow;
void pal_vga_scratch_reset(PAL_VgaScratchShadow *, rg_offset address);
void pal_vga_scratch_forget(PAL_VgaScratchShadow *);
/* At the exact address: affected planes lose knowledge unless their
 * final bytes are supplied in known (subset of affected). Values are
 * actual resulting bytes, NOT raw guest CPU input to VGA logic. */
void pal_vga_scratch_observe(PAL_VgaScratchShadow *, rg_offset address,
                             unsigned affected, unsigned known, const rg_u8 value[4]);
/* Source must be a trusted private saved image, never the aperture.
 * Publish resulting evidence only after successful physical restore. */
int pal_vga_scratch_from_store(PAL_VgaScratchShadow *, const RG_VideoStore *,
                               rg_offset address);

/* Conservative per-owner reachability ledger. Bits mark canonical
 * 4KiB row groups that ANY plane might have been written through.
 * A clean group is evidence only relative to this exact, immutable
 * private backing after verified physical restore. No VRAM reads.
 * Covers the existing 4MiB context capacity limit (1MiB per plane). */
#define PAL_VGA_ROW_GROUP 4096UL
#define PAL_VGA_ROW_GROUPS 256u
typedef struct PAL_VgaScratchCoverage {
    const RG_VideoStore *store;
    rg_u8 dirty[PAL_VGA_ROW_GROUPS/8u];
} PAL_VgaScratchCoverage;
int pal_vga_coverage_begin(PAL_VgaScratchCoverage *,const RG_VideoStore *);
void pal_vga_coverage_forget(PAL_VgaScratchCoverage *);
int pal_vga_coverage_mark(PAL_VgaScratchCoverage *,rg_offset first,rg_offset last);
int pal_vga_coverage_clean(const PAL_VgaScratchCoverage *,rg_offset);
int pal_vga_coverage_choose(const PAL_VgaScratchCoverage *,PAL_VgaScratchShadow *,
                           const RG_VideoStore *);

/* Stable same-device binding. Base VGA uses NULL for all four
 * callbacks, capacity exactly 256KiB. Extended chipset provides all
 * four, and opaque per-image extra storage. Extra capture/restore
 * runs with screen blank, AC/DAC normalized; restores target
 * extension state before plane replay, MUST NOT access aperture.
 * Ordinary plane capture preserves physical latches on success.
 * The explicitly authorized initial capture may pass BOTH latch
 * arguments NULL for a memory-only read, discarding old latches.
 * Restore always establishes the requested latch state.
 * No callbacks after final hidden-phase replay. */
typedef struct PAL_VgaContextIo {
    const PAL_VgaPlaneIo *io;
    rg_offset capacity;
    void *cookie;
    int (*capture_extra)(void *, void *);
    int (*restore_extra)(void *, const void *);
    int (*capture_planes)(void *, const RG_VideoStore *, rg_u8 *, unsigned,
                          const PAL_VgaLatchScratch *, PAL_VgaLatchImage *);
    int (*restore_planes)(void *, const RG_VideoStore *, rg_u8 *, unsigned,
                          rg_offset, const PAL_VgaLatchImage *);
} PAL_VgaContextIo;

typedef struct PAL_VgaContextImage {
    const PAL_VgaContextIo *binding; /* same live device only */
    const RG_VideoStore *store;       /* independent backing, caller owned */
    void *extra;                    /* independent extension image */
    PAL_VgaRegisterState regs;
    PAL_VgaAccessState access;
    PAL_VgaLatchImage latches;
    rg_offset scratch_address;
    unsigned valid;
} PAL_VgaContextImage;

/* Caller initializes image.store/extra; binding, image, verification
 * and transfer buffer must be disjoint and live. All clients revoked,
 * access shadow accurate, scratch bytes proven, hardware eligible
 * and exclusively quiescent. Successful capture leaves hardware
 * blanked with normalized AC/DAC; NOT safe to resume without restore.
 * No allocation, BIOS, VMM or implicit grants. Failures fault owner. */
int pal_vga_context_capture(const PAL_VgaContextIo *, PAL_VgaContextImage *,
                             const PAL_VgaAccessState *, const PAL_VgaScratchShadow *,
                             rg_u8 *, unsigned);
/* Optional CR22/GC04 readback, on explicitly qualified clones only.
 * Call with screen blank; no aperture access. Selectors and GC04
 * restored, AC/DAC untouched. Successful reads do NOT prove support. */
int pal_vga_read_latches_cr22(const PAL_VgaPaletteIo *,PAL_VgaLatchImage *);
/* Same fenced normal capture, but qualified CR22 replaces scratch
 * evidence. Original VRAM is read and verified without writes. The
 * saved row is used only during restore, from verified backing.
 * Physical latches no longer preserved after the memory read; caller
 * must restore before granting any access. */
int pal_vga_context_capture_direct(const PAL_VgaContextIo *,PAL_VgaContextImage *,
    const PAL_VgaAccessState *,rg_offset,rg_u8 *,unsigned);

/* Startup ONLY: platform has exclusive known-good hardware authority,
 * all producers fenced, explicitly permits discarding prior hidden
 * AC/DAC transactions and latches (not ordinary VM suspension).
 * image.binding/store/extra set to independent invalid backing.
 * Capture actual registers/palette and all VRAM without any aperture
 * writes; second read-only pass verifies all backing against hardware; use real captured bytes at chosen per-plane scratch row as
 * the normalized target latch contents. Not a claim about the old
 * latches or the phases at entry. Scratch row may be visible: no
 * guess of an unused address. Success leaves scanout blanked, with
 * complete private initial target; MUST restore before grant.
 * Full capture/restore uses existing qualified same-board primitives.
 * Caller owns recovery on any hardware/backing failure. */
int pal_vga_context_capture_initial(const PAL_VgaContextIo *,
    PAL_VgaContextImage *,rg_offset,rg_u8 *,unsigned);

/* Read-only image. Restore registers/extra/planes/latches/hidden
 * phases, then restore original blank bit via SEQ (no status read).
 * Caller uses ownership manager to publish grant only on success.
 * verification distinct from image.regs; scratch evidence returned
 * only on success from target backing, not a hardware read.
 * No arbitrary timing/board config replay: adapter must qualify
 * transition and extension reset ordering before invoking. */
int pal_vga_context_restore(const PAL_VgaContextIo *, const PAL_VgaContextImage *,
                             PAL_VgaRegisterState *verification,
                             PAL_VgaScratchShadow *scratch,
                             rg_u8 *, unsigned);
#endif
