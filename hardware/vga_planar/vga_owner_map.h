#ifndef PAL_VGA_OWNER_MAP_H
#define PAL_VGA_OWNER_MAP_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_context.h"

/* Platform-neutral observed physical-owner routing, not an emulator
 * or a hardware grant. The platform serializes actual port events and
 * reports every writable CPU aperture exposure before granting it.
 * This interface may read approved ordinary registers only, never
 * aperture, AC/DAC/status or a hidden side-effect register. Selector
 * writes are permitted ONLY during closed-aperture revalidation,
 * with exact selector readback/restoration; never register data OUT. */
typedef struct PAL_VgaOwnerReadIo {
    void *cookie;
    int (*read)(void *,unsigned,rg_u8 *);
    int (*select)(void *,unsigned,rg_u8);
} PAL_VgaOwnerReadIo;
typedef enum PAL_VgaOwnerMapEvent {
    PAL_VGA_OWNER_UNKNOWN=0,
    PAL_VGA_OWNER_UNCHANGED,
    PAL_VGA_OWNER_CHANGED
} PAL_VgaOwnerMapEvent;

typedef enum PAL_VgaOwnerConfig {
    PAL_VGA_CONFIG_STABLE=0,
    PAL_VGA_CONFIG_RESET, /* qualified synchronous reset in progress */
    PAL_VGA_CONFIG_BLOCKED /* no recovery within this backing epoch */
} PAL_VgaOwnerConfig;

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
    /* Explicit capability: during a blanked synchronous reset and
     * ordinary clock/Misc programming, all VRAM stays unchanged
     * with CPU apertures closed; only standard mapping fields
     * need fresh readback at release. Never assume for extensions. */
    unsigned standard_reset;
    /* Only a recognized non-configuration extension data write
     * handled by the existing observer, e.g. a bank selector.
     * Must be pure. Gets normalized data port, effective indexed
     * selector (including selector from an atomic word), and value.
     * The supplied register/access state is still pre-event.
     * NULL means no such write is admitted. */
    int (*extension_data)(const void *,const PAL_VgaRegisterState *,
                          const PAL_VgaAccessState *,unsigned port,unsigned index,rg_u8 value);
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
    PAL_VgaOwnerConfig config;
} PAL_VgaOwnerMap;

int pal_vga_owner_map_bind(PAL_VgaOwnerMap *,const PAL_VgaContextIo *,
                            const PAL_VgaOwnerMapOps *,void *);
int pal_vga_owner_map_bind_ibm(PAL_VgaOwnerMap *,const PAL_VgaContextIo *);
void pal_vga_owner_map_clear(PAL_VgaOwnerMap *);
int pal_vga_owner_map_seed(PAL_VgaOwnerMap *,const PAL_VgaContextImage *,
                            PAL_VgaRegisterState *);
/* Record potential writes before the platform's independent grant.
 * Returns zero for suspended configuration or invalid block. This
 * is admission bookkeeping, never physical authority; NULL retains
 * the prior conservative unknown-map fallback. */
int pal_vga_owner_map_expose(PAL_VgaOwnerMap *,rg_offset,PAL_VgaScratchShadow *);
/* Predict required closure before the actual scalar or atomic
 * indexed OUT. Includes potentially unqualified configuration
 * writes and ordinary mapping changes. No hardware or ledger changes. */
int pal_vga_owner_map_needs_fence(PAL_VgaOwnerMap *,const PAL_VgaAccessState *,
                                 unsigned port,unsigned width,unsigned value);
/* After any required verified closure, before actual OUT. Suspend
 * direct grants during reset or unqualified configuration. */
void pal_vga_owner_map_prepare(PAL_VgaOwnerMap *,const PAL_VgaAccessState *,
                               unsigned port,unsigned width,unsigned value);
/* Pending/blocked configuration cannot grant a page or capture. */
int pal_vga_owner_map_ready(const PAL_VgaOwnerMap *);
/* Only after actual complete aperture revocation/readback under
 * the same serialized physical-owner scope, BEFORE the OUT.
 * End current exposure, not the immutable backing/dirty-row epoch.
 * Do not call on an attempted or incomplete revoke. */
void pal_vga_owner_map_closed(PAL_VgaOwnerMap *);
/* Return zero on failed closed-aperture refresh transport; caller
 * must fault the serialized physical route, even after actual OUT. */
int pal_vga_owner_map_observe(PAL_VgaOwnerMap *,const PAL_VgaOwnerReadIo *,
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
