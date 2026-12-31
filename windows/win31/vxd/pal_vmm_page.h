#ifndef PAL_VMM_PAGE_H
#define PAL_VMM_PAGE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vmm_guest.h"
#include "pal_v86_client.h"

typedef enum PAL_Win31PageResult {
    PAL_WIN31_PAGE_HANDLED=0, /* decoded byte only, not instruction retirement */
    PAL_WIN31_PAGE_DENIED,
    PAL_WIN31_PAGE_OUTSIDE,
    PAL_WIN31_PAGE_BAD_FRAME,
    PAL_WIN31_PAGE_NEEDS_DECODE,
    PAL_WIN31_PAGE_NEEDS_PHYSICAL,
    PAL_WIN31_PAGE_UNSUPPORTED,
    PAL_WIN31_PAGE_IMAGE_FAULT,
    PAL_WIN31_PAGE_RETIRED, /* normalized instruction completion only */
    PAL_WIN31_PAGE_NATIVE_RETIRED, /* actual checked native frame published */
    PAL_WIN31_PAGE_TERMINAL, /* event attempted or native publication uncertain */
    PAL_WIN31_PAGE_TEXT_RAM /* retry original instruction on private RAM */
} PAL_Win31PageResult;

/* Hook_V86_Page supplies PAGE NUMBER and VM handle, not byte offset,
 * access direction, instruction, or data. Classify only, never map
 * a page or read/write backing; not native callback return codes.
 * Hooks for non-VGA pages are outside this adapter. */
PAL_Win31PageResult pal_win31_page_fault(const RG_VideoMap *,
                                       unsigned long handle,unsigned long page);

/* A qualified instruction decoder must provide the exact
 * guest physical byte address within the reported fault page,
 * direction (0 read, 1 write), and width (only 1 admitted).
 * Synchronous, serialized, no retained raw frame. HANDLED consumes
 * the decoded byte, NOT the CPU instruction; caller must already
 * guarantee safe one-event completion. Never call for complex/
 * partially executed instructions. Read changes *byte only on
 * success; write preserves it. No page map or physical fallback. */
PAL_Win31PageResult pal_win31_page_byte(const RG_VideoMap *,
                  PAL_Win31GuestLookup,void *,unsigned long handle,
                  unsigned long page,rg_offset address,unsigned width,
                  unsigned writing,rg_u8 *byte);
/* Complete one private byte MOV in a caller-qualified, serialized
 * current VM snapshot. Exact lifetime ref, proven code fetch below
 * VGA, and publishable normalized frame are required. No native
 * client-stack acquisition/publication or physical mediation here.
 * RETIRED is NOT Hook_V86_Page success until native publication.
 * Every other result leaves the frame unchanged; IMAGE_FAULT may
 * invalidate backing and must not be retried blindly. */
PAL_Win31PageResult pal_win31_page_instruction(const RG_VideoMap *,
                  PAL_Win31GuestLookup,void *,RG_VideoVmRef,
                  unsigned long page,RG_V86Frame *,RG_V86Fetch,void *);
/* A native private-page transaction, not a physical-owner route.
 * The caller must establish real serialized current-VM/lifetime,
 * stable code, no debug/interrupt shadow and exclusion of competing
 * producers for the entire operation. Scope is checked repeatedly;
 * there is no default approval. Explicit restart_clear is used only
 * with independently qualified ordinary MOV restart semantics.
 * All VMM operations are supplied through the real native client IO
 * boundary. No mapping, physical bus fallback, or D0 dependency. */
typedef int (*PAL_Win31PageScope)(void *,RG_VideoVmRef);
PAL_Win31PageResult pal_win31_page_native_instruction(const RG_VideoMap *,
                  PAL_Win31GuestLookup,void *,RG_VideoVmRef,unsigned long page,
                  const PAL_Win31V86Io *,PAL_Win31PageScope,void *,
                  unsigned restart_clear);
/* Staged native owner retirement for a pure MEDIATE admission,
 * never a DIRECT mapping grant. Caller establishes the exact
 * serialized current V86 fault (including PM aliases, debugger
 * and interrupt-shadow exclusion) and resident bookkeeping
 * serialization even if stronger proof is subsequently lost.
 * On TERMINAL latch both logical map and resident bus/evidence;
 * no additional native service or implicit recovery. The platform
 * must take terminal callback disposition and prohibit execution. */
struct PAL_Win31VddContext;
PAL_Win31PageResult pal_win31_page_native_owner_instruction(RG_VideoMap *,
                  struct PAL_Win31VddContext *,RG_VideoVmRef,unsigned long page,
                  const PAL_Win31V86Io *,PAL_Win31PageScope,void *,
                  unsigned restart_clear);
#endif
