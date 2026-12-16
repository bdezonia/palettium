#ifndef PAL_VGA_TEXT_SEED_H
#define PAL_VGA_TEXT_SEED_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_vm_storage.h"
#include "rg_video_map.h"

/* Exact video-related BIOS data read by the platform: 0040:0049-0066
 * and 0040:0084-008A inclusive (little endian). Not a whole BDA, IVT,
 * firmware state, or machine-independent BIOS emulator. */
typedef struct PAL_VgaTextBios {
    rg_u8 low[30];
    rg_u8 high[7];
} PAL_VgaTextBios;

#define PAL_VGA_TEXT_GLYPHS 256u
#define PAL_VGA_TEXT_HEIGHT 16u

/* Immutable private startup seed. Stable caller-owned storage, no
 * lease and no saved desktop pixels; never allocate on a small stack.
 * Extra storage independently owned, copied by a board callback
 * which MUST qualify bank-zero text compatibility without hardware.
 * Retire before registry/binding teardown; no reuse across sessions. */
typedef struct PAL_VgaTextSeed {
    const PAL_VgaContextIo *binding;
    const RG_VideoVmRegistry *registry;
    const RG_VideoMap *map;
    RG_VideoVmRef system;
    void *extra;
    PAL_VgaSeedExtra extra_copy;
    PAL_VgaRegisterState regs;
    PAL_VgaAccessState access;
    PAL_VgaTextBios bios;
    rg_u8 glyph[PAL_VGA_TEXT_GLYPHS][PAL_VGA_TEXT_HEIGHT];
    unsigned pending,valid;
} PAL_VgaTextSeed;

/* ONLY inside the authorized first-system capture callback, after
 * successful complete initial capture but BEFORE returning to the
 * coordinator. Caller attests actual firmware-compatible mode 03,
 * qualified board/display mapping, firmware-approved font/palette
 * and BIOS data read from the exact same quiet startup boundary.
 * Platform must not provide a late desktop or guest source. Seed
 * zero-initialized; extra independent from all context storage.
 * Copies only active map-zero glyph rows, not glyph padding or VRAM
 * elsewhere. Normalizes target cursor locations to zero. Source and
 * live hardware untouched. A successful capture is only a candidate.
 * A refusal/failure leaves seed invalid. */
int pal_vga_text_seed_capture(PAL_VgaTextSeed *,const RG_VideoMap *,
    const PAL_VgaVmStorage *,RG_VideoVmRef,const PAL_VgaTextBios *,
    void *,PAL_VgaSeedExtra);

/* Finalize the candidate immediately with the actual bootstrap result.
 * Discard it on failure; only after successful arm and verified first
 * system grant is it usable. No late acceptance or automatic retry. */
int pal_vga_text_seed_accept(PAL_VgaTextSeed *,const RG_VideoMap *,RG_VideoMapResult);

/* Readable target BIOS bytes only from a valid immutable seed. Exact
 * matching is required against the target VM's observed BIOS fields.
 * Other BIOS/ROM/IVT state remains the adapter's responsibility. */
const PAL_VgaTextBios *pal_vga_text_seed_bios(const PAL_VgaTextSeed *);
int pal_vga_text_seed_bios_matches(const PAL_VgaTextSeed *,const PAL_VgaTextBios *);

/* Fresh non-system CREATING guest only, exact generation and same
 * registry/binding. Platform already installed and verified matching
 * BIOS state for this exact guest and serialized all execution.
 * Generate ALL private backing, then compare a separate read pass.
 * Blank 8 text pages in the qualified aligned odd/even layout,
 * approved map-zero glyphs only; all padding and other bytes zero.
 * Normalized captured AC/DAC state and newly defined zero latches.
 * No hardware/BIOS access, allocation, publication or grant.
 * Keep guest blocked until separate publication/readiness and routes
 * are coherent. Recheck BIOS before publishing if not serialized.
 * Partial backing is disposable on failure; complete retry allowed. */
PAL_VgaVmStorageResult pal_vga_vm_storage_seed_text(PAL_VgaVmStorage *,
    RG_VideoVmRef,const PAL_VgaTextSeed *,const PAL_VgaTextBios *,rg_u8 *,unsigned);
#endif
