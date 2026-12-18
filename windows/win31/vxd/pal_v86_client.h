#ifndef PAL_WIN31_V86_CLIENT_H
#define PAL_WIN31_V86_CLIENT_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pallife.h"
#include "rg_v86_byte.h"

/* The native VMM service boundary. All functions execute synchronously
 * within an independently proven, serialized current VM callback.
 * The caller supplies the exact VMM handle/lifetime and real service
 * implementation. No device reservation, physical bus or guest-supplied
 * flat address is part of this interface. */
typedef struct PAL_Win31V86Io {
    unsigned long (PAL_LIFE_CALL *current)(void);
    unsigned long (PAL_LIFE_CALL *locate)(unsigned long,unsigned long *);
    int (PAL_LIFE_CALL *pte)(unsigned long,unsigned long *);
    rg_u8 (PAL_LIFE_CALL *read)(unsigned long);
    void (PAL_LIFE_CALL *write32)(unsigned long,unsigned long);
} PAL_Win31V86Io;

enum {
    PAL_V86_CLIENT_PENDING=0, PAL_V86_CLIENT_OK, PAL_V86_CLIENT_CONTEXT,
    PAL_V86_CLIENT_HIGH, PAL_V86_CLIENT_ADDRESS, PAL_V86_CLIENT_CALLBACK,
    PAL_V86_CLIENT_CHANGED, PAL_V86_CLIENT_FIRST_PTE, PAL_V86_CLIENT_LAST_PTE
};
/* Zero on new lifetime; never reuse through VM handle recycle. Values
 * are observations from the trusted native boundary, not authorization
 * by themselves. Keep the qualified pointer stable within a transaction.
 * The caller independently guarantees the exact registry lifetime. */
typedef struct PAL_Win31V86Client {
    unsigned long vm,frame,high;
    unsigned long detail,candidate,high_candidate,callback_frame;
    unsigned long first_pte,last_pte;
} PAL_Win31V86Client;

/* Verify actual current VM, VMCB frame pointer and high alias, plus
 * writable mapped frame endpoints. If nonzero, callback must be the
 * actual INT2F client pointer, never page-hook EBP. No U/S assumption
 * for native Win3.1 frame pages. No read or write of client memory. */
int pal_win31_v86_bind(const PAL_Win31V86Io *,PAL_Win31V86Client *,
                     unsigned long vm,unsigned long callback);
int pal_win31_v86_snapshot(const PAL_Win31V86Io *,PAL_Win31V86Client *,
                         unsigned long vm,RG_V86Frame *);
/* Require successfully written PTE outputs; no false positive from an
 * unwritten buffer. Low/high aliases must have equal access and PFN;
 * page must be current guest and within first MiB. */
int pal_win31_v86_pte(const PAL_Win31V86Io *,unsigned long,unsigned long *);
int pal_win31_v86_alias(const PAL_Win31V86Io *,const PAL_Win31V86Client *,
                     unsigned long address,unsigned long mask,unsigned long *frame);
int pal_win31_v86_closed(const PAL_Win31V86Io *,const PAL_Win31V86Client *,
                       unsigned long page);

/* One actual byte event. Writes receive decoded source, reads must
 * fill value before success. The event owns its private/hardware state
 * proof, may not schedule/reenter, and must not modify the client frame.
 * Failure is terminal to the caller even if the event was partial. */
typedef int (*PAL_Win31V86Event)(void *,const RG_V86Byte *,rg_u8 *);
typedef enum PAL_Win31V86Completion {
    PAL_V86_COMPLETE_REFUSED=0,      /* no event called */
    PAL_V86_COMPLETE_EVENT_FAILED,   /* called once; no publication */
    PAL_V86_COMPLETE_STATE_LOST,     /* event succeeded; no publication */
    PAL_V86_COMPLETE_PUBLISH_FAILED, /* some writes may have occurred */
    PAL_V86_COMPLETE_RETIRED
} PAL_Win31V86Completion;

/* Consume exactly one previously decoded scalar byte MOV in a current,
 * checked native V86 frame, on the EXACT reported closed page A0..FF.
 * Caller must prove serialized scope, stable instruction fetch and that
 * debug/interrupt-shadow semantics need no reproduction. No general
 * authorization to clear RF: allow_restart_clear=1 is restricted to a
 * separately qualified single ordinary MOV fault context. On entry
 * before holds the ORIGINAL, unnormalized native flags. CPU frame
 * matches before event and again after event. Publish only destination
 * byte/register, permitted RF clear, IP last; verify all normalized
 * fields and both aliases. Nothing except RETIRED authorizes guest
 * continuation; no retry after an event has been attempted. */
PAL_Win31V86Completion pal_win31_v86_complete(
    const PAL_Win31V86Io *,PAL_Win31V86Client *,unsigned long page,
    const RG_V86Frame *,const RG_V86Byte *,unsigned allow_restart_clear,
    PAL_Win31V86Event,void *);
/* Validate the exact normalized original frame and both closed
 * aliases, using the same checked native pointer binding. */
int pal_win31_v86_matches(const PAL_Win31V86Io *,PAL_Win31V86Client *,
                         unsigned long page,const RG_V86Frame *);

/* A guarded consumer additionally proves scope, immutable code
 * and unchanged frame backing through the event and each native
 * publication. The guard is pure; it must not assume original
 * GPR/IP after the first permitted native store. No default guard. */
typedef int (*PAL_Win31V86Check)(void *);
PAL_Win31V86Completion pal_win31_v86_complete_guarded(
    const PAL_Win31V86Io *,PAL_Win31V86Client *,unsigned long page,
    const RG_V86Frame *,const RG_V86Byte *,unsigned allow_restart_clear,
    PAL_Win31V86Event,void *,PAL_Win31V86Check,void *);
#endif
