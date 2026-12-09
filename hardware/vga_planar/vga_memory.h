#ifndef PAL_VGA_MEMORY_H
#define PAL_VGA_MEMORY_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_context.h"

/* Canonical physical address within EACH plane. The chipset/CPU
 * address decoder supplies legal read plane and candidate write-plane
 * mask (before SEQ map-mask filtering); no bank or CPU address here.
 * All four latches refer to the same canonical address in this subset.
 * An unresolved mapping must not be guessed. */
typedef struct PAL_VgaMemAddress {
    rg_offset address;
    unsigned read_plane;
    unsigned write_planes;
} PAL_VgaMemAddress;

/* Decode only verified sequential A000 64KiB organization. Explicit
 * plane-window page (0 for unbanked VGA, verified read/write page for
 * ET4000 as appropriate), not a packed framebuffer offset. No chain4,
 * odd/even, linear SVGA, address alias or special chipset mode assumed.
 * Caller establishes that page is correct for direction and hardware. */
int pal_vga_memory_sequential(const PAL_VgaRegisterState *, rg_offset capacity,
                               rg_offset physical, unsigned page, PAL_VgaMemAddress *);

/* CPU byte location only, NOT a resolved VGA datapath address.
 * Explicit board profile selects packing, never inferred from CPU
 * address or chipset name. No statement about latch loading, read
 * mode 1, write ALU or map-mask bypass. Do not pass this location
 * to the virtual memory API until these semantics are qualified.
 * Candidates for bank-zero BIOS 03/13 organizations only. */
typedef enum PAL_VgaLocationLayout {
    PAL_VGA_LOCATION_ODD_ALIGNED,
    PAL_VGA_LOCATION_CHAIN_ALIGNED,
    PAL_VGA_LOCATION_CHAIN_PACKED
} PAL_VgaLocationLayout;
typedef struct PAL_VgaMemLocation {
    rg_offset row;
    unsigned read_plane, write_candidates;
} PAL_VgaMemLocation;
int pal_vga_memory_location(const PAL_VgaRegisterState *,rg_offset capacity,
                            rg_offset physical,PAL_VgaLocationLayout,
                            PAL_VgaMemLocation *);

/* Result of one byte write, with no hardware/backing effects.
 * Affected planes may have unknown final bytes if old latches are
 * unknown; known is a subset of affected. No read-before-write allowed:
 * VGA writes use PREVIOUS latches, not destination contents. */
typedef struct PAL_VgaWriteEffect {
    unsigned affected, known;
    rg_u8 bytes[4];
} PAL_VgaWriteEffect;

int pal_vga_memory_effect(const PAL_VgaRegisterState *, const PAL_VgaMemAddress *,
                           const PAL_VgaLatchImage *, rg_u8 host, PAL_VgaWriteEffect *);

/* One successfully completed physical guest write, with authoritative
 * pre-write latch state (or invalid latches). Unknown address/register
 * state invalidates scratch entirely. Known address with unknown data
 * invalidates only affected planes of that address. No I/O. */
int pal_vga_memory_observe_write(PAL_VgaScratchShadow *, const PAL_VgaRegisterState *,
                                 const PAL_VgaMemAddress *, const PAL_VgaLatchImage *,
                                 rg_u8 host);

/* Pure read-mode datapath: input is the four just-loaded bytes. */
int pal_vga_memory_read_value(const PAL_VgaRegisterState *, const PAL_VgaMemAddress *,
                               const PAL_VgaLatchImage *, rg_u8 *);

/* Virtual byte access to an independent saved context. Caller MUST
 * hold serialized virtual ownership; never pass physical apertures
 * as backing. Address and register image must have been resolved from
 * actual guest state. Unsupported/invalid inputs refuse before I/O.
 * Backing failures invalidate the entire image (possibly partial write);
 * adapter must revoke corresponding manager saved permission. A write
 * with unknown latch contents is refused, never guessed; a complete
 * saved context always has valid latches.
 * Read loads all four latches, write leaves them alone. No rendering,
 * port emulation, BIOS state or CPU instruction decoding. */
int pal_vga_virtual_read(PAL_VgaContextImage *, const PAL_VgaMemAddress *, rg_u8 *);
int pal_vga_virtual_write(PAL_VgaContextImage *, const PAL_VgaMemAddress *, rg_u8);
#endif
