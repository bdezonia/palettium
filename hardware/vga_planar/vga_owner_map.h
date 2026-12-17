#ifndef PAL_VGA_OWNER_MAP_H
#define PAL_VGA_OWNER_MAP_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_context.h"

/* Platform-neutral observed physical-owner routing, not an emulator
 * or a hardware grant. The platform serializes actual port events and
 * reports every writable CPU aperture exposure before granting it.
 * This interface may read approved ordinary registers only, never
 * aperture, AC/DAC/status or a hidden side-effect register. No OUT. */
typedef struct PAL_VgaOwnerReadIo {
    void *cookie;
    int (*read)(void *,unsigned,rg_u8 *);
} PAL_VgaOwnerReadIo;
typedef enum PAL_VgaOwnerMapEvent {
    PAL_VGA_OWNER_UNKNOWN=0,
    PAL_VGA_OWNER_UNCHANGED,
    PAL_VGA_OWNER_CHANGED
} PAL_VgaOwnerMapEvent;

/* Each chipset supplies actual qualified code for the existing
 * same-device binding. seed copies relevant state from a successfully
 * restored private image. rows returns a conservative inclusive
 * canonical interval for ALL writes to a given CPU interval (not
 * just the plane selected at one endpoint). Unknown/aliasing routes
 * fail. extension handles nonstandard port/selector events in bus
 * order, with pre-event standard access state; returns CHANGED if
 * reachability must be recomputed, UNKNOWN if no longer provable.
 * Callbacks use only their caller-owned board state; never map memory,
 * transfer VRAM, allocate, or authorize anything. NULL extension
 * supports only the standard qualified VGA register path. */
typedef struct PAL_VgaOwnerMapOps {
    int (*seed)(void *,const PAL_VgaContextImage *);
    int (*rows)(const void *,const PAL_VgaRegisterState *,rg_offset,
                rg_offset,rg_offset,rg_offset *,rg_offset *);
    PAL_VgaOwnerMapEvent (*extension)(void *,const PAL_VgaRegisterState *,
              const PAL_VgaAccessState *,const PAL_VgaOwnerReadIo *,
              unsigned,int,rg_u8);
} PAL_VgaOwnerMapOps;

/* One object per exclusive physical device; zero-init before bind.
 * No OS or chipset-specific fields. A single backing remains
 * immutable for the life of a verified restored-owner epoch.
 * The caller lends its disjoint register-verification workspace
 * between restores; thus we need no second full palette image. */
typedef struct PAL_VgaOwnerMap {
    const PAL_VgaContextIo *binding;
    const PAL_VgaOwnerMapOps *ops;
    void *board;
    PAL_VgaRegisterState *regs;
    PAL_VgaScratchCoverage coverage;
    unsigned long exposed;
    unsigned valid, ever_exposed;
} PAL_VgaOwnerMap;

int pal_vga_owner_map_bind(PAL_VgaOwnerMap *,const PAL_VgaContextIo *,
                            const PAL_VgaOwnerMapOps *,void *);
int pal_vga_owner_map_bind_ibm(PAL_VgaOwnerMap *,const PAL_VgaContextIo *);
void pal_vga_owner_map_clear(PAL_VgaOwnerMap *);
int pal_vga_owner_map_seed(PAL_VgaOwnerMap *,const PAL_VgaContextImage *,
                            PAL_VgaRegisterState *);
void pal_vga_owner_map_expose(PAL_VgaOwnerMap *,rg_offset,PAL_VgaScratchShadow *);
/* Before an ordinary standard VGA OUT (width=1 or atomic indexed
 * width=2), predict whether any currently exposed block would lose
 * its qualified write-row decoder. Pure prospective check; does
 * not write hardware or coverage. Neither extension changes nor
 * sequencer reset are certified by this path. */
int pal_vga_owner_map_needs_fence(PAL_VgaOwnerMap *,unsigned port,unsigned width,unsigned value);
/* Only after actual complete aperture revocation/readback under
 * the same serialized physical-owner scope, BEFORE the OUT.
 * End current exposure, not the immutable backing/dirty-row epoch.
 * Do not call on an attempted or incomplete revoke. */
void pal_vga_owner_map_closed(PAL_VgaOwnerMap *);
void pal_vga_owner_map_observe(PAL_VgaOwnerMap *,const PAL_VgaOwnerReadIo *,
                              const PAL_VgaAccessState *,PAL_VgaScratchShadow *,
                              unsigned,int,rg_u8);
int pal_vga_owner_map_choose(const PAL_VgaOwnerMap *,PAL_VgaScratchShadow *,
                              const RG_VideoStore *);

/* Shared range calculation for known monotone sequential or qualified
 * bank-zero ordinary replace layouts. Board adapter establishes
 * sequential write plane-page or routed eligibility; not a general
 * bank multiplier. A board with other layouts implements its own
 * rows callback. Physical interval must fit in one 4KiB CPU block. */
struct PAL_VgaGuestProfile;
int pal_vga_owner_map_range(const struct PAL_VgaGuestProfile *,
                  const PAL_VgaRegisterState *,rg_offset,unsigned,int,
                  rg_offset,rg_offset,rg_offset *,rg_offset *);
#endif
