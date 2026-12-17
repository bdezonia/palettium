#ifndef PAL_WIN31_VDD_CONTEXT_H
#define PAL_WIN31_VDD_CONTEXT_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_bus.h"
#include "vga_context.h"
#include "vga_guest_profile.h"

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
    /* Once a same-board image is verified and restored, this ledger
     * names exactly that immutable private backing. verification is
     * also the observed live CPU map between restore transactions. */
    PAL_VgaScratchCoverage coverage;
    const PAL_VgaGuestProfile *profile;
    PAL_VgaQualifiedBoard board;
    unsigned long exposed;
    rg_u8 bank;
    unsigned route_valid,port_busy;
} PAL_Win31VddContext;
/* board must be independently identified on this live machine;
 * NONE preserves the old conservative unknown-page policy. No
 * board is inferred from the port inventory or VRAM size. */
int pal_win31_vdd_context_bind(PAL_Win31VddContext *,PAL_Win31VddBus *,
    const PAL_Win31VddFence *,const PAL_VgaContextIo *,rg_u8 *,unsigned,
    PAL_VgaQualifiedBoard);
/* Before an actual direct mapping attempt. Current serialized
 * owner association is checked by the page hook. Unknown mappings
 * poison the ledger; no memory read or new physical grant here. */
void pal_win31_vdd_context_page(PAL_Win31VddContext *,unsigned long);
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
#endif
