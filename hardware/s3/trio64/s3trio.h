#ifndef PAL_S3TRIO_H
#define PAL_S3TRIO_H
#include "rg_hardware.h"

/* Initial target: original 86C764 Trio64 (ID 8811h), not Trio32,
 * Trio64V+, ViRGE or a generic S3 probe. OEM BIOS mode candidate. */
#define S3TRIO_BIOS_640X480X8 0x69u
typedef struct S3TrioPort {
    void *cookie;
    rg_u8 (*in_port)(void *,unsigned);
    void (*out_port)(void *,unsigned,rg_u8);
    rg_u8 (*mem_read)(void *,unsigned);
    void (*mem_write)(void *,unsigned,rg_u8);
    int (*set_mode)(void *,unsigned); /* platform must confirm BIOS mode */
    int (*resume_mode)(void *,unsigned); /* optional non-clearing reentry */
    void (*restore)(void *);         /* required; called after any attempt */
    void (*mem_read_block)(void *,unsigned,rg_u8 *,unsigned);
    void (*mem_write_block)(void *,unsigned,const rg_u8 *,unsigned);
    /* Optional native 16-bit enhanced command port access. */
    unsigned (*in_word)(void *,unsigned);
    void (*out_word)(void *,unsigned,unsigned);
    /* Optional synchronous task-context diagnostic on first timeout.
     * Must not access video or attempt recovery/replay. */
    void (*engine_fault)(void *,unsigned,unsigned,unsigned);
} S3TrioPort;

typedef struct S3TrioIdentity {
    unsigned crtc;
    rg_u8 chip, id_hi, id_lo, revision, config;
    rg_offset reported_bytes;
} S3TrioIdentity;

/* Index-only snapshot: preserves CRTC index, never writes CRTC data,
 * sets modes or touches VRAM. Refuses unknown IDs/capacity. */
int s3trio_identify(const S3TrioPort *,S3TrioIdentity *);
rg_offset s3trio_memory_size(rg_u8 config);

/* Raw post-mode snapshot for native diagnostics. Physical banked packed
 * storage is only published after layout, pitch and gate validation. */
typedef struct S3TrioLayout {
    rg_u8 cr01,cr07,cr12,cr13,cr31,cr35,cr3a,cr43,cr51,cr53,cr58,cr5e,cr67,cr6a;
    rg_u8 cr0c,cr0d,cr69,seq2,seq4,gc0,gc1,gc3,gc4,gc5,gc6,gc8;
    rg_u8 misc,cr40,cr50;
    unsigned height, stride;
} S3TrioLayout;

typedef struct S3TrioEngine {
    volatile unsigned stage, enabled, prepared, epoch;
    unsigned fault, submitted;
    RG_Device *mirror; /* optional RAM-only authoritative screen */
    unsigned cr40_before,cr50_before,cr40_after,cr50_after,adv_before,adv_after;
    unsigned last_status;
    unsigned long fills, blits, fallbacks;
    unsigned rearms, interrupted;
} S3TrioEngine;

typedef enum S3TrioBankScheme {
    S3TRIO_BANK_CR6A=0, S3TRIO_BANK_LEGACY
} S3TrioBankScheme;
typedef struct S3TrioState {
    S3TrioPort io;
    S3TrioIdentity id;
    S3TrioLayout layout;
    S3TrioEngine engine;
    S3TrioBankScheme bank_scheme;
    unsigned mode_attempted, bank;
    volatile unsigned active, bank_valid; /* VDD callback may invalidate */
    unsigned stage; /* 1 identity, 2 BIOS, 3 layout, 4 banking, 5 ready */
} S3TrioState;

void s3trio_setup(S3TrioState *,S3TrioPort);
void s3trio_make_hardware(S3TrioState *,RG_Hardware *);
/* Reversible visible-aperture isolation test, before publishing GDI.
 * Requires an active, exclusive CPU aperture; never use after a fault. */
int s3trio_bank_smoke(S3TrioState *);
/* Restore mode/layout without clearing or accessing VRAM; only legacy
 * banked sessions with the engine paused. Called by platform ownership code. */
int s3trio_resume(S3TrioState *);
/* Read live register layout without changing cached state or aperture.
 * Caller owns hardware and excludes cursor/other indexed I/O. */
int s3trio_snapshot_layout(S3TrioState *,S3TrioLayout *);
/* Explicit opt-in: call after successful mode and bank validation,
 * before publishing the device to drawing/cursor callers. */
int s3trio_enable_engine(S3TrioState *,RG_Device *);
/* Platform ownership callback: flags only; no port I/O. */
void s3trio_pause_engine(S3TrioState *);
/* Validate the prepared canonical bank-zero engine gate/pitch in the VDD mode
 * callback. No enhanced command port accesses. */
int s3trio_engine_capture_mode(S3TrioState *);
/* Rebuild engine registers inside the mode callback, without dispatch
 * or task-context fault notification. No drawing until publication. */
int s3trio_rearm_engine(S3TrioState *,RG_Device *);
/* Flags only; call after verified foreground framebuffer replay. */
void s3trio_publish_engine(S3TrioState *);
#endif
