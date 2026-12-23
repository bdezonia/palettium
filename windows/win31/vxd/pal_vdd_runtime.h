#ifndef PAL_WIN31_VDD_RUNTIME_H
#define PAL_WIN31_VDD_RUNTIME_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_page_route.h"
#include "pal_vdd_switch.h"
#include "pal_vmm_alloc.h"
#include "vga_vm_storage.h"
#include "pal_vdd_session.h"

/* Shared selected-VDD startup composition. Hardware profile and
 * independent actual platform proofs are supplied by its native
 * board/OS adapter, not by this orchestration. All are resident.
 * No default success for missing public APIs, lifecycle or scope. */
typedef struct PAL_Win31VddRuntimeConfig {
    const PAL_VgaResourcePorts *ports;
    PAL_VddNativeAttest attest;
    void *cookie;
    const PAL_VgaContextIo *(*board)(void *,const PAL_VgaPlaneIo *,PAL_VgaOwnerMap *);
    void *system_extra;
    PAL_Win31PageServices allocation;
    rg_u8 *buffer;
    unsigned size;
    rg_offset initial_scratch;
    PAL_VddFenceScope fence_scope;
    int (*boot_authorize)(void *,RG_VideoVmRef);
    RG_VideoTransitionRoutes routes;
    PAL_VddSwitchScope switch_scope;
    PAL_VddCurrentProof io_scope;
    PAL_Win31GuestLookup lookup;
    const PAL_Win31V86Io *client;
    PAL_Win31PageScope retire_scope;
    /* Remaining real lifecycle and public-message policy, including
     * shutdown. If no session is configured, also all DOS VM lifetime
     * handling. Does not replace Sys_Critical_Init..Sys_VM_Init/focus. */
    PAL_VddControlRoute lifecycle;
    /* Optional real guest lifetime integration; board and BIOS proofs
     * are still independent selected-platform responsibilities. */
    const PAL_VddSessionConfig *session;
    /* Deliberately restricted native first-boot candidate. No guest
     * lifetime, no private byte retirement, no other owner. Never used
     * as authority to change a native page or port alone. */
    unsigned system_only;
    /* Raw one-guest lab. Keep the desktop as the sole physical owner. */
    unsigned private_lab;
} PAL_Win31VddRuntimeConfig;

typedef struct PAL_Win31VddRuntime {
    PAL_Win31VddRuntimeConfig config;
    PAL_Win31VddControlContext *control;
    PAL_Win31VddIoContext *io;
    PAL_Win31VddSwitch *switcher;
    PAL_Win31VddPageRoute *page;
    PAL_Win31VddNative native;
    PAL_Win31VddBus bus;
    PAL_VgaOwnerMap owner_map;
    PAL_Win31VddContext context;
    PAL_Win31VddFence fence;
    RG_VideoOwner owner;
    RG_VideoVmRegistry registry;
    RG_VideoProducer producer;
    RG_VideoMap map;
    RG_VideoTransition transition;
    PAL_Win31PageBlock system_pages;
    PAL_VgaVmStorage system;
    PAL_VddSession session;
    unsigned prepared,booted,failed,entry_restored;
} PAL_Win31VddRuntime;

/* Bind BEFORE actual selected DDB critical init. No OS/hardware
 * access; no guest route until successful system bootstrap.
 * Distinct caller-owned zero-initialized native entry objects. */
int pal_win31_vdd_runtime_bind(PAL_Win31VddRuntime *,
    PAL_Win31VddControlContext *,PAL_Win31VddIoContext *,
    PAL_Win31VddSwitch *,PAL_Win31VddPageRoute *,
    const PAL_Win31VddRuntimeConfig *);
/* Full closed-route audit for newly attached guest, unchanged owner. */
int pal_win31_vdd_runtime_refence(PAL_Win31VddRuntime *);
/* Terminal, single-system-only: fence, restore untouched original
 * entry capture without saving the departing desktop over it. No regrant.
 * Entry is the state observed by VMM, NOT necessarily pre-WIN DOS.
 * Call release only after separately verified entry BIOS restoration. */
int pal_win31_vdd_runtime_restore_entry(PAL_Win31VddRuntime *);
int pal_win31_vdd_runtime_release_system(PAL_Win31VddRuntime *);
#endif
