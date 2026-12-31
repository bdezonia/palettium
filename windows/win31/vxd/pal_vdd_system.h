#ifndef PAL_WIN31_VDD_SYSTEM_H
#define PAL_WIN31_VDD_SYSTEM_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_selected.h"
#include "pal_vdd_ingress.h"
#include "vga_bios_data.h"

/* Explicit board selection, not autodetection. Each board-specific
 * implementation supplies a complete known port inventory/context.
 * The shared Win386 platform is not aware of chipset registers. */
typedef struct PAL_VddSystemBoard {
    PAL_VgaResourcePorts ports;
    void *cookie,*extra;
    const PAL_VgaContextIo *(*bind)(void *,const PAL_VgaPlaneIo *,PAL_VgaOwnerMap *);
    /* Guest-capable sessions supply independent seed and per-VM storage. */
    void *seed_extra,*guest_extra;
    PAL_VgaSeedExtra seed_copy;
    int (*guest_prepare)(void *,PAL_VgaVmStorage *);
} PAL_VddSystemBoard;
int pal_vdd_system_board_vga(PAL_VddSystemBoard *);
int pal_vdd_system_board_et4k(PAL_VddSystemBoard *);

/* A deliberately restricted single-system-VM bring-up configuration.
 * It assumes an explicitly selected, qualified card in a clean
 * single-CPU Win386 lab with no foreign raw-video ring-0/IRQ producer.
 * The native ingress and VMM observation check enforce the VM/callback
 * part of that contract. Actual PM alias and hardware qualification
 * remain mandatory before an installable VDD is labeled supported. */
typedef struct PAL_VddSystemPlatform {
    PAL_Win31VddRuntime *runtime;
    PAL_VddSystemBoard board;
    PAL_VgaBiosData entry_bios;  /* actual VMM entry, may be WIN.COM graphics logo */
    rg_u8 transfer[4096];
    unsigned entry_bios_valid,terminating,restored,exited;
    unsigned long rejected,unavailable_grab; /* resident lab callback address */
} PAL_VddSystemPlatform;
int pal_win31_vdd_system_config(PAL_VddSystemPlatform *,PAL_Win31VddRuntime *,
    const PAL_VddSystemBoard *,const PAL_Win31PageServices *,
    const PAL_Win31V86Io *,unsigned long unavailable_grab,PAL_VddSelectedConfig *);
/* Zero-initialized, resident for the entire DDB lifetime. */
typedef struct PAL_VddPrivatePlatform {
    PAL_VddSystemPlatform desktop;
    PAL_VddSessionConfig session;
    PAL_VddGuestRecord guest;
    PAL_VgaTextSeed seed;
    PAL_VddTextPair frames;
    PAL_TextLease text_page;
    /* Resident, non-yielding 32-bit system timer. No VM execution ticks. */
    unsigned long (PAL_LIFE_CALL *system_ms)(void);
    RG_VideoVmRef modified_ref;
    unsigned long modified_ms;
    /* Read the current VM status only outside reentry and VMM debugging.
     * A mismatch vetoes the fault. A match alone cannot authorize it. */
    int (*undebugged_status)(unsigned long vm,unsigned long *status);
    /* Pure, resident proof of a synchronous guest instruction fault,
     * with no debug or interrupt shadow to reproduce. Null in raw images.
     * Rechecked through publication, including after IP changes. */
    int (*instruction_scope)(RG_VideoVmRef,unsigned long page);
} PAL_VddPrivatePlatform;
int pal_win31_vdd_private_config(PAL_VddPrivatePlatform *,PAL_Win31VddRuntime *,
    const PAL_VddSystemBoard *,const PAL_Win31PageServices *,
    const PAL_Win31V86Io *,unsigned long,unsigned long (*)(unsigned long),
    PAL_VddSelectedConfig *);
#endif
