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
 * mode 1, write ALU or map-mask bypass. Bank-zero BIOS 03/13
 * organizations; v0216 native evidence at representative offsets. */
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

/* CPU routing separates the returned/stored byte row from the
 * row loaded into all four latches by a read. For observed aligned
 * odd/even and chain4, latch row is the unrounded CPU offset;
 * packed chain4 uses the same row as the byte. No nonzero bank,
 * read-mode-1 or alternate address layouts inferred. Caller
 * establishes authoritative board profile and bank-zero mapping. */
typedef struct PAL_VgaCpuRoute {
    PAL_VgaMemAddress byte;
    rg_offset latch_address;
} PAL_VgaCpuRoute;
int pal_vga_memory_route(const PAL_VgaRegisterState *,rg_offset capacity,
                         rg_offset physical,PAL_VgaLocationLayout,PAL_VgaCpuRoute *);

/* Resolve an ordinary replace write only (mode 0, no rotate/ALU/
 * enabled set/reset, full bit mask). Existing map-mask filtering
 * still applies. Do not generalize chained masked/ALU writes from
 * sequential tests. No I/O. */
int pal_vga_route_write_ready(const PAL_VgaRegisterState *,const PAL_VgaCpuRoute *);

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

/* Routed access to saved private storage, same ownership/failure
 * contract. Read mode 0 only: load latches from latch_address and
 * return selected byte from byte.address; a different row requires
 * one additional backing byte read, never changes the saved latches.
 * Write limited to ordinary replace; modeled to preserve latches
 * (v0221 samples confirm bank-zero BIOS 03/13 replace writes
 * on tested IBM VGA and ET4000AX; adapter qualifies the subset).
 * Route must be freshly decoded from the current guest state. */
int pal_vga_virtual_routed_read(PAL_VgaContextImage *,const PAL_VgaCpuRoute *,rg_u8 *);
int pal_vga_virtual_routed_write(PAL_VgaContextImage *,const PAL_VgaCpuRoute *,rg_u8);
#endif
