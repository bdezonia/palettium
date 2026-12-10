#ifndef PAL_VMM_IO_H
#define PAL_VMM_IO_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vmm_guest.h"

/* Host-testable Win3.1 VMM I/O callback boundary. These are scalar
 * copies of the native register arguments, NOT the client register
 * structure at EBP, and NOT an assembly stack layout. Values are
 * DWORDs even when host unsigned long is wider. No native hooks. */
typedef struct PAL_Win31IoTrap {
    unsigned long eax; /* OUT payload; low AL returned on handled IN */
    unsigned long ebx; /* native VM handle */
    unsigned long ecx; /* VMM IOType */
    unsigned long edx; /* port */
} PAL_Win31IoTrap;

/* Published scalar VM I/O type encodings. No flags are masked away.
 * Non-byte/word-output forms are not yet implemented. */
#define PAL_WIN31_IO_BYTE_IN  0x00UL
#define PAL_WIN31_IO_BYTE_OUT 0x04UL
#define PAL_WIN31_IO_WORD_OUT 0x0cUL

typedef enum PAL_Win31IoResult {
    PAL_WIN31_IO_HANDLED=0,
    PAL_WIN31_IO_DENIED,
    PAL_WIN31_IO_UNSUPPORTED,
    PAL_WIN31_IO_IMAGE_FAULT,
    PAL_WIN31_IO_NEEDS_PHYSICAL,
    PAL_WIN31_IO_BAD_FRAME
} PAL_Win31IoResult;

/* Deliver only a CURRENT VMM trap, synchronously with the entire
 * registry/owner/mapping domain serialized. Never queue a raw handle
 * or frame for replay after lifecycle changes. Mapping coordinator must
 * be READY. No EIP/flags manipulation, Simulate_IO, hardware
 * fallback, implicit clock sampling or native instruction retirement.
 * Only HANDLED consumes the private event. NEEDS_PHYSICAL identifies
 * the live owner but grants no physical access and consumes nothing.
 * For IN only, HANDLED replaces AL in the supplied EAX scalar; other
 * bytes preserved. On OUT and every refusal/fault frame is unchanged.
 * IMAGE_FAULT may invalidate the private snapshot, not consume I/O. */
PAL_Win31IoResult pal_win31_io_dispatch(const RG_VideoMap *,
                          PAL_Win31GuestLookup,void *,PAL_Win31IoTrap *);
#endif
