#ifndef PAL_WIN31_VDD_CONTEXT_H
#define PAL_WIN31_VDD_CONTEXT_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_bus.h"
#include "vga_context.h"
#include "vga_owner_map.h"

/* Resident owner backend. Registry slot.storage must point to an image
 * (as in PAL_VgaVmStorage), not a board-specific VM wrapper. Board
 * binding is initialized separately against bus.io, with exact board
 * capacity and extension operations. All objects remain resident.
 * Caller must keep access/scratch evidence current through the
 * physical route; invalidate evidence after unobserved writes/phase
 * changes. Ordinary capture refuses unknown evidence. No new renderer
 * or private PM protocol. */
typedef struct PAL_Win31VddContext {
    PAL_Win31VddBus *bus;
    const PAL_Win31VddFence *fence;
    const PAL_VgaContextIo *binding;
    rg_u8 *buffer;
    unsigned size;
    PAL_VgaAccessState access;
    PAL_VgaScratchShadow scratch;
    PAL_VgaRegisterState verification;
    /* Independently selected, resident hardware-side reachability
     * adapter. NULL means no direct-page admission. */
    PAL_VgaOwnerMap *owner_map;
    unsigned port_busy;
} PAL_Win31VddContext;
/* owner_map, if supplied, must already be bound to this exact
 * device. A board's identity and qualification are chosen outside
 * the OS layer. NULL permits port-only context use, not direct page grants. */
int pal_win31_vdd_context_bind(PAL_Win31VddContext *,PAL_Win31VddBus *,
    const PAL_Win31VddFence *,const PAL_VgaContextIo *,rg_u8 *,unsigned,
    PAL_VgaOwnerMap *);
/* Before an actual direct mapping attempt. Current serialized
 * owner association is checked by the page hook. DIRECT commits
 * possible writes; MEDIATE/UNPROVEN/BLOCKED refuse without
 * committing. No memory read, retirement or physical grant here. */
PAL_VgaOwnerAdmission pal_win31_vdd_context_page(PAL_Win31VddContext *,unsigned long);
extern const RG_VideoOps pal_win31_vdd_context_ops;
/* Startup capture callback, only after real bootstrap authorization
 * and native map fence. Does not publish or restore the image. */
int pal_win31_vdd_context_initial(PAL_Win31VddContext *,PAL_VgaContextImage *,rg_offset);
/* Physical foreground I/O only, in the already verified serialized
 * VMM callback. No save/restore bus transaction or aperture mapping.
 * Ordinary VGA-compatible six-bit DAC is the board contract.
 * The caller retains the traps for ALL owner and nonowner I/O. */
int pal_win31_vdd_context_owner(const PAL_Win31VddContext *,const RG_VideoMap *,unsigned long);
int pal_win31_vdd_context_port(PAL_Win31VddContext *,const RG_VideoMap *,
                             unsigned long,unsigned long,unsigned,unsigned long *);
/* Staged live-owner decoded byte, not a native instruction callback.
 * Caller proves serialized current exact lifetime and safe retirement
 * scope including PM aliases. All V86 pages are fenced before real
 * aperture access; no direct mapping or native frame publication.
 * FAULT is terminal even if failure occurred during closure. */
PAL_VgaLiveResult pal_win31_vdd_context_byte(PAL_Win31VddContext *,
                     const RG_VideoMap *,RG_VideoVmRef,unsigned long page,
                     rg_offset address,unsigned width,unsigned writing,rg_u8 *);

/* Checked variant: mandatory guard is a read-only, synchronous
 * proof of exact instruction/frame/lifetime. Recheck AFTER VMM
 * closure + bus acquisition and after the byte, before publishing
 * its result. Not an authorization to resume the VM. */
typedef int (*PAL_Win31VddByteGuard)(void *);
PAL_VgaLiveResult pal_win31_vdd_context_byte_checked(PAL_Win31VddContext *,
                     const RG_VideoMap *,RG_VideoVmRef,unsigned long page,
                     rg_offset address,unsigned width,unsigned writing,rg_u8 *,
                     PAL_Win31VddByteGuard,void *);
/* Resident terminal bookkeeping only, even after late scope loss.
 * No new physical/VMM I/O, no automatic reset or saved-image edit. */
void pal_win31_vdd_context_quarantine(PAL_Win31VddContext *);

#endif
