#ifndef PAL_WIN31_VDD_RESOURCES_H
#define PAL_WIN31_VDD_RESOURCES_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_resource_ports.h"
#include "pal_vm_events.h"
#include "pal_vdd_abi.h"

#define PAL_VDD_APERTURE_FIRST 0xa0u
#define PAL_VDD_APERTURE_COUNT 32u
#define PAL_VDD_PAGE_WORDS 9u
#define PAL_VDD_APERTURE_WORD 5u
#define PAL_VDD_APERTURE_MASK 0xffffffffUL

/* Native initialization seam. All operations synchronous, no reentry,
 * no hardware I/O, callbacks to user modes or allocation except the
 * VMM resource reservation performed by assign. Identity must attest
 * that this actual resident DDB is the one sole selected display VDD,
 * with known complete hardware decode inventory and compatible VDD
 * ABI (NOT solely SYSTEM.INI, a sample ID, or a guest capability).
 * No such native attestation is implemented by this module.
 *
 * query: copy nine DWORDs, zero VM = global. Early reserve checks
 * only global; Device_Init checks actual system inherited claim
 * separately before hook installation. identity(vm=0) certifies
 * selected DDB/board authority, not an early system VM handle.
 * assign: global only, page number not byte address, flags=0.
 * hook_page / install_port: success iff actual native CF clear.
 * global_trap: no independent result (v0245). Not proof of execution
 * coverage. No unhook/untrap/rollback operations. The first
 * failure requires the future control entry to abort Windows startup.
 */
typedef struct PAL_Win31VddResourceOps {
    int (*identity)(void *,unsigned long,const PAL_VgaResourcePorts *);
    int (*query)(void *,unsigned long,unsigned long *);
    int (*assign)(void *,unsigned,unsigned);
    int (*hook_page)(void *,unsigned);
    int (*install_port)(void *,unsigned);
    void (*global_trap)(void *,unsigned);
} PAL_Win31VddResourceOps;

typedef enum PAL_VddResourcePhase {
    PAL_VDD_RES_EMPTY=0,PAL_VDD_RES_RESERVING,PAL_VDD_RES_RESERVED,
    PAL_VDD_RES_HOOKING,PAL_VDD_RES_REGISTERED,PAL_VDD_RES_FAILED,
    PAL_VDD_RES_CLOSED
} PAL_VddResourcePhase;
typedef enum PAL_VddResourceError {
    PAL_VDD_RES_ERR_NONE=0,PAL_VDD_RES_ERR_INPUT,PAL_VDD_RES_ERR_IDENTITY,
    PAL_VDD_RES_ERR_QUERY,PAL_VDD_RES_ERR_CONFLICT,PAL_VDD_RES_ERR_ASSIGN,
    PAL_VDD_RES_ERR_READBACK,PAL_VDD_RES_ERR_SYSTEM_CLAIM,PAL_VDD_RES_ERR_PAGE_HOOK,
    PAL_VDD_RES_ERR_PORT_HOOK,PAL_VDD_RES_ERR_SEQUENCE
} PAL_VddResourceError;

typedef struct PAL_Win31VddResources {
    PAL_VddResourcePhase phase;
    PAL_VddResourceError error;
    unsigned detail; /* exact failing page/port or zero */
    unsigned long system;
    PAL_VgaResourcePorts ports;
    const PAL_Win31VddResourceOps *ops;
    void *cookie;
    unsigned assigned,hooked,installed,global_attempts;
} PAL_Win31VddResources;

/* Called once during Sys_Critical_Init before system VM exists.
 * Zero state at entry, stable ops/cookie until exit.
 * Full legacy 128KiB is reserved (mono and color windows included).
 * Probe/auxiliary device must not call this; identity must refuse.
 * A false result is a fatal startup failure, not a retry invitation. */
int pal_win31_vdd_reserve(PAL_Win31VddResources *,
        const PAL_Win31VddResourceOps *,void *,const PAL_VgaResourcePorts *,
        unsigned long control);
/* Device_Init only, actual system. Recheck identity and both bitmaps
 * before installing any page/port hook. Does not map any page.
 * Every successful hook is retained in exact partial-progress counts. */
int pal_win31_vdd_register(PAL_Win31VddResources *,unsigned long system,
                           unsigned long control);
/* Registration alone is NOT video authority or permission to run.
 * Requires separate producer/scheduler fence, initial image and routes. */
int pal_win31_vdd_registered(const PAL_Win31VddResources *);
/* Close gate on exit; intentionally no service invocation or claims
 * that VMM resources were reclaimed. VMM session teardown owns that. */
void pal_win31_vdd_resources_close(PAL_Win31VddResources *);
#endif
