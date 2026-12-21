#ifndef PAL_VGA_OWNER_MAP_H
#define PAL_VGA_OWNER_MAP_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_memory.h"

/* Platform-neutral observed physical-owner routing, not an emulator
 * or a hardware grant. The platform serializes actual port events and
 * reports every writable CPU aperture exposure before granting it.
 * This interface may read approved ordinary registers only, never
 * aperture, DAC/status or a hidden side-effect register. A board-qualified
 * repeat may read the current AC selector and its already-selected data
 * with all pages closed. These reads do not select or change AC phase. Selector
 * writes are permitted ONLY during closed-aperture revalidation,
 * with exact selector readback/restoration; never register data OUT. */
typedef struct PAL_VgaOwnerReadIo {
    void *cookie;
    int (*read)(void *,unsigned,rg_u8 *);
    int (*select)(void *,unsigned,rg_u8);
} PAL_VgaOwnerReadIo;
/* Compare ordinary indexed controls and restore the saved selector, even
 * after an intermediate mismatch. Requires serialized, closed access. */
int pal_vga_owner_check_indices(const PAL_VgaOwnerReadIo *,unsigned port,rg_u8 saved,
                                const rg_u8 *indices,const rg_u8 *expected,unsigned count);
int pal_vga_owner_attr_equals(const PAL_VgaOwnerReadIo *,const PAL_VgaRegisterState *,
                              rg_u8 index,rg_u8 expected);
typedef enum PAL_VgaOwnerMapEvent {
    PAL_VGA_OWNER_UNKNOWN=0,
    PAL_VGA_OWNER_UNCHANGED,
    PAL_VGA_OWNER_CHANGED,
    PAL_VGA_OWNER_PENDING, /* fenced first byte of a board transaction */
    PAL_VGA_OWNER_MISMATCH, /* inventory or readback contradicted */
    PAL_VGA_OWNER_REFUSED_WRITE /* indexed OUT, prior byte supplied */
} PAL_VgaOwnerMapEvent;

/* Prospective direct exposure is not a physical grant. Only DIRECT
 * permits the platform to attempt one; MEDIATE is a known range
 * that would leave neither a clean group nor a disjoint exact witness.
 * A staged live byte event is available for qualified
 * access, but MEDIATE alone is never native callback success. */
typedef enum PAL_VgaOwnerAdmission {
    PAL_VGA_ADMIT_UNPROVEN=0,
    PAL_VGA_ADMIT_DIRECT,
    PAL_VGA_ADMIT_MEDIATE,
    PAL_VGA_ADMIT_BLOCKED
} PAL_VgaOwnerAdmission;

/* Observation runs inside the same serialized callback as its
 * actual I/O. CLOSE requires verified revocation before resuming. */
typedef enum PAL_VgaOwnerObservation {
    PAL_VGA_OBSERVE_FAULT=0,
    PAL_VGA_OBSERVE_OK,
    PAL_VGA_OBSERVE_CLOSE
} PAL_VgaOwnerObservation;

typedef struct PAL_VgaOwnerWrite {
    unsigned port,index;
    rg_u8 value;
} PAL_VgaOwnerWrite;

typedef enum PAL_VgaOwnerConfig {
    PAL_VGA_CONFIG_STABLE=0,
    PAL_VGA_CONFIG_RESET, /* qualified synchronous reset in progress */
    PAL_VGA_CONFIG_SEQUENCE, /* board must qualify next observation */
    PAL_VGA_CONFIG_BLOCKED, /* no recovery within this backing epoch */
    PAL_VGA_CONFIG_PROFILE_RESET /* board-qualified ordered transaction */
} PAL_VgaOwnerConfig;

/* A qualified aperture block can currently decode no video RAM.
 * EMPTY is distinct from an unsupported/unknown mapping. */
#define PAL_VGA_ROWS_UNKNOWN 0
#define PAL_VGA_ROWS_INTERVAL 1
#define PAL_VGA_ROWS_EMPTY 2

/* Each chipset supplies actual qualified code for the existing
 * same-device binding. seed copies relevant state from a successfully
 * restored private image. rows returns a conservative inclusive
 * canonical interval for ALL writes to a given CPU interval (not
 * just the plane selected at one endpoint), or EMPTY for a known
 * inactive aperture block. Unknown/aliasing routes fail. extension handles nonstandard port/selector events in bus
 * order, with pre-event standard access state; returns CHANGED if
 * reachability must be recomputed, UNKNOWN if no longer provable.
 * Callbacks use only their caller-owned board state; never map memory,
 * transfer VRAM, allocate, or authorize anything. NULL extension
 * supports only the standard qualified VGA register path. */
/* A board can qualify an ordered set of owner data writes. The common
 * observer still verifies selectors, extensions and each standard OUT.
 * Both boundary checks run with the aperture closed. */
typedef struct PAL_VgaResetProfile {
    const PAL_VgaOwnerWrite *writes;
    unsigned count;
    int (*verify)(void *,const PAL_VgaRegisterState *,const PAL_VgaOwnerReadIo *,int release);
} PAL_VgaResetProfile;

typedef struct PAL_VgaOwnerMapOps {
    int (*seed)(void *,const PAL_VgaContextImage *);
    /* Non-NULL candidate is a recognized prospective extension
     * data OUT, NOT an observed write. Compute rows for that event
     * without modifying live board state; unsupported -> zero. */
    int (*rows)(const void *,const PAL_VgaRegisterState *,const PAL_VgaOwnerWrite *,
                rg_offset,rg_offset,rg_offset,rg_offset *,rg_offset *);
    PAL_VgaOwnerMapEvent (*extension)(void *,const PAL_VgaRegisterState *,
              const PAL_VgaAccessState *,const PAL_VgaOwnerReadIo *,
              unsigned,int,rg_u8,rg_u8 *prior);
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
                          const PAL_VgaAccessState *,const PAL_VgaOwnerWrite *);
    /* Exact decoded live byte through a qualified physical aperture. Direction-specific canonical address; only qualified
     * pipeline semantics. No I/O. Separate from range admission. */
    int (*byte)(const void *,const PAL_VgaRegisterState *,rg_offset,
                    rg_offset,int,PAL_VgaMemAddress *);
    /* Snapshot live latches using exact scratch; same device,
     * no hidden AC/DAC or KEY transition. Optional; without it a
     * latch-dependent scratch write cannot be completed. */
    int (*snapshot)(const void *,const PAL_VgaContextIo *,
                    const PAL_VgaLatchScratch *,PAL_VgaLatchImage *);
    /* Qualified VGA-compatible IOAS selection and CR22 latch read.
     * Inactive CRTC reads and active CR22 reads cannot change VRAM
     * or the address decoder. No extension read/write permission. */
    unsigned passive_crtc_reads;
    /* Sole VGA decoder with IOAS disabling the opposite CRTC pair.
     * Separate opt-in because passive reads imply no write policy. */
    unsigned inactive_crtc_writes;
    /* An observed PENDING extension keeps all apertures closed.
     * Only the board may verify the immediate continuation. */
    /* Optional single observed read before completion. Pure predicate,
     * never initiates I/O or permits aperture access. */
    int (*sequence_read)(const PAL_VgaRegisterState *,unsigned,rg_u8);
    int (*finish_sequence)(void *,const PAL_VgaRegisterState *,
                           const PAL_VgaOwnerReadIo *,unsigned,rg_u8,unsigned read_seen);
    /* Pure selection at assertion. The chosen immutable profile remains
     * pinned as the caller programs new Misc and sequencer values. */
    const PAL_VgaResetProfile *(*select_reset)(const void *,const PAL_VgaRegisterState *,
                                               const PAL_VgaAccessState *);
    /* Optional board-specific read of the physical prior for a qualified
     * indexed repeat. Nonzero requires a fence even on an atomic OUTW. */
    int (*repeat_prior)(const void *,const PAL_VgaRegisterState *,
                        const PAL_VgaOwnerWrite *,rg_u8 *);
    /* Optional read-only detail for a ready but unproven page. Return zero
     * to retain the standard page diagnostic. Never an admission input. */
    unsigned long (*row_diagnostic)(const void *,const PAL_VgaRegisterState *,rg_offset,unsigned);
} PAL_VgaOwnerMapOps;

/* Optional same-device absolute byte transport, separate from the
 * sequential A000 plane-copy interface. ready is pure. The byte
 * callback must perform exactly one original-layout bus access. */
typedef struct PAL_VgaLiveIo {
    const PAL_VgaPlaneIo *planes;
    void *cookie;
    int (*ready)(void *,rg_offset,unsigned);
    int (*byte)(void *,rg_offset,unsigned,rg_u8 *);
} PAL_VgaLiveIo;
/* Retain the first causal observation, not merely the eventual
 * refusal of an aperture fault. Diagnostic only, never authority. */
typedef enum PAL_VgaOwnerLossReason {
    PAL_VGA_LOSS_NONE=0, PAL_VGA_LOSS_SELECTOR, PAL_VGA_LOSS_READBACK,
    PAL_VGA_LOSS_CONFIGURATION, PAL_VGA_LOSS_ACCESS_PHASE,
    PAL_VGA_LOSS_EXTENSION, PAL_VGA_LOSS_CONTRADICTION,
    PAL_VGA_LOSS_REFRESH, PAL_VGA_LOSS_INACTIVE_WRITE,
    PAL_VGA_LOSS_SEQUENCE, PAL_VGA_LOSS_INDEXED_WRITE
} PAL_VgaOwnerLossReason;
typedef struct PAL_VgaOwnerLoss {
    PAL_VgaOwnerLossReason reason;
    unsigned port;
    rg_u8 writing,index,value,prior;
} PAL_VgaOwnerLoss;
/* One object per exclusive physical device; zero-init before bind.
 * No OS or chipset-specific fields. A single backing remains
 * immutable for the life of a verified restored-owner epoch.
 * The caller lends its disjoint register-verification workspace
 * between restores; thus we need no second full palette image. */
typedef struct PAL_VgaOwnerMap {
    const PAL_VgaContextIo *binding;
    const PAL_VgaOwnerMapOps *ops;
    const PAL_VgaLiveIo *live;
    void *board;
    PAL_VgaRegisterState *regs;
    PAL_VgaScratchCoverage coverage;
    unsigned long exposed;
    /* Last expose attempt only: (physical page << 8) | 1 for unknown
     * rows, or | 2 for a range outside the coverage store. */
    unsigned row_failure;
    unsigned valid, ever_exposed, sequence_read_seen, reset_step;
    const PAL_VgaResetProfile *active_reset;
    PAL_VgaOwnerConfig config;
    PAL_VgaOwnerLoss loss;
    /* First unsupported standard transition, even if no epoch loss
     * occurs. Diagnostic only, never consulted for authorization. */
    PAL_VgaOwnerWrite blocked_write;
    rg_u8 blocked_prior, attr_repeat_pending;
} PAL_VgaOwnerMap;

int pal_vga_owner_map_bind(PAL_VgaOwnerMap *,const PAL_VgaContextIo *,
                            const PAL_VgaOwnerMapOps *,void *);
int pal_vga_owner_map_bind_live(PAL_VgaOwnerMap *,const PAL_VgaLiveIo *);
int pal_vga_owner_map_bind_ibm(PAL_VgaOwnerMap *,const PAL_VgaContextIo *);
void pal_vga_owner_map_clear(PAL_VgaOwnerMap *);
/* The restore transaction cannot publish an owner whose required map
 * failed to seed. Distinguish failure from a supported port-only
 * context (no map selected at all). */
typedef enum PAL_VgaSeedResult {
    PAL_VGA_SEED_OK=0, PAL_VGA_SEED_UNBOUND, PAL_VGA_SEED_IMAGE,
    PAL_VGA_SEED_STORE, PAL_VGA_SEED_SHADOW, PAL_VGA_SEED_BOARD,
    PAL_VGA_SEED_COVERAGE
} PAL_VgaSeedResult;
PAL_VgaSeedResult pal_vga_owner_map_seed(PAL_VgaOwnerMap *,const PAL_VgaContextImage *,
                                         PAL_VgaRegisterState *);
/* Epoch provenance is separate from the reset/configuration gate.
 * A stable config alone is not evidence of a seeded owner map. */
typedef enum PAL_VgaEpochStatus {
    PAL_VGA_EPOCH_READY=0, PAL_VGA_EPOCH_ABSENT, PAL_VGA_EPOCH_UNBOUND,
    PAL_VGA_EPOCH_NO_SHADOW, PAL_VGA_EPOCH_INVALID_SHADOW,
    PAL_VGA_EPOCH_INVALID, PAL_VGA_EPOCH_NO_STORE, PAL_VGA_EPOCH_CAPACITY
} PAL_VgaEpochStatus;
PAL_VgaEpochStatus pal_vga_owner_map_epoch_status(const PAL_VgaOwnerMap *);
/* Transactional admission before the independent physical grant.
 * Only DIRECT commits potential writes and active exposure; a
 * precise, disjoint witness can replace the clean-group requirement.
 * Refused attempts cannot change history/scratch; no qualified map is
 * UNPROVEN, never an implicit permission. */
/* Pure admission classification for a candidate fault page. No
 * dirty ledger, exposure or witness changes even for DIRECT. */
PAL_VgaOwnerAdmission pal_vga_owner_map_preview(const PAL_VgaOwnerMap *,rg_offset,
                                                const PAL_VgaScratchShadow *);
PAL_VgaOwnerAdmission pal_vga_owner_map_expose(PAL_VgaOwnerMap *,rg_offset,
                                              PAL_VgaScratchShadow *);
/* Predict required closure before the actual scalar or atomic
 * indexed OUT. Includes configuration, unqualified reach and loss
 * of the final clean group, including projected extension changes.
 * No hardware, board-state or ledger changes. */
int pal_vga_owner_map_needs_fence(PAL_VgaOwnerMap *,const PAL_VgaAccessState *,
                                 const PAL_VgaScratchShadow *,unsigned port,unsigned width,unsigned value);
/* After any required verified closure, before actual OUT. Suspend
 * direct grants during reset or unqualified configuration. */
void pal_vga_owner_map_prepare(PAL_VgaOwnerMap *,const PAL_VgaAccessState *,
                               unsigned port,unsigned width,unsigned value);
void pal_vga_owner_map_prepare_io(PAL_VgaOwnerMap *,const PAL_VgaAccessState *,
                               unsigned port,unsigned width,unsigned value,const PAL_VgaOwnerReadIo *,
                               PAL_VgaScratchShadow *);
/* Pending/blocked configuration cannot grant a page or capture. */
int pal_vga_owner_map_ready(const PAL_VgaOwnerMap *);
/* Only after actual complete aperture revocation/readback under
 * the same serialized physical-owner scope (before an unsafe OUT
 * or before callback return if actual readback requires closure).
 * End current exposure, not the immutable backing/dirty-row epoch.
 * Do not call on an attempted or incomplete revoke. */
void pal_vga_owner_map_closed(PAL_VgaOwnerMap *);
/* CLOSE on unadmitted actual reach (including post-OUT readback).
 * No guest write may interleave actual OUT, readback and verified
 * closure. FAULT means the serialized route must fail terminally. */
PAL_VgaOwnerObservation pal_vga_owner_map_observe(PAL_VgaOwnerMap *,const PAL_VgaOwnerReadIo *,
                              const PAL_VgaAccessState *,PAL_VgaScratchShadow *,
                              unsigned,int,rg_u8);
int pal_vga_owner_map_choose(const PAL_VgaOwnerMap *,PAL_VgaScratchShadow *,
                              const RG_VideoStore *);

/* Live event, not an instruction or physical mapping grant.
 * All physical producers and aliases must be fenced, exposed==0.
 * Ready is pure; call before acquiring the transfer scope.
 * The backing remains immutable. Exact witness survives dirtying
 * its group; capture uses the shadow rather than rereading backing.
 * FAULT means possible physical effects, evidence discarded. */
typedef enum PAL_VgaLiveResult {
    PAL_VGA_LIVE_REFUSED=0,PAL_VGA_LIVE_DONE,PAL_VGA_LIVE_FAULT
} PAL_VgaLiveResult;
int pal_vga_owner_byte_ready(const PAL_VgaOwnerMap *,rg_offset,unsigned);
PAL_VgaLiveResult pal_vga_owner_byte(PAL_VgaOwnerMap *,PAL_VgaScratchShadow *,
                                      rg_offset,unsigned,rg_u8 *);
/* Guarded consumer revalidates its external event proof immediately
 * before the single original-mapping read/write, AFTER any snapshot
 * and backing access. Guard must be pure and never touch hardware. */
typedef int (*PAL_VgaLiveGuard)(void *);
PAL_VgaLiveResult pal_vga_owner_byte_guarded(PAL_VgaOwnerMap *,
                     PAL_VgaScratchShadow *,rg_offset,unsigned,rg_u8 *,
                     PAL_VgaLiveGuard,void *);


/* Shared range calculation for known monotone sequential or qualified
 * bank-zero ordinary replace layouts, including blocks outside their
 * decoded aperture. Board adapter establishes
 * sequential write plane-page or routed eligibility; not a general
 * bank multiplier. A board with other layouts implements its own
 * rows callback. Physical interval must fit in one 4KiB CPU block. */
struct PAL_VgaGuestProfile;
int pal_vga_owner_map_range(const struct PAL_VgaGuestProfile *,
                  const PAL_VgaRegisterState *,rg_offset,unsigned,int,
                  rg_offset,rg_offset,rg_offset *,rg_offset *);
#endif
