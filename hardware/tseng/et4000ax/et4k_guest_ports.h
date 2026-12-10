#ifndef PAL_ET4K_GUEST_PORTS_H
#define PAL_ET4K_GUEST_PORTS_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "et4k_context.h"
#include "vga_guest_ports.h"

/* Same serialized saved-image ownership gate as VGA. The supplied
 * adapter must be the established ET4K_ContextIo for this image.
 * Its capture contract establishes enabled KEY; it does not preserve
 * arbitrary incoming KEY state. Only qualified segmented 3CD bank
 * byte access is added. KEY/mode-control writes and other extension
 * transactions are not consumed. No hardware I/O. Base VGA accesses
 * use the shared port model; unknown indexed words remain atomic.
 * Nonzero bank values do NOT qualify chained CPU memory routing. */
PAL_VgaGuestResult et4k_guest_check(PAL_VgaGuestMemory *,const ET4K_ContextIo *);
PAL_VgaGuestResult et4k_guest_port_read(PAL_VgaGuestMemory *,const ET4K_ContextIo *,
                                        const PAL_VgaPortModel *,unsigned,rg_u8 *);
PAL_VgaGuestResult et4k_guest_port_write(PAL_VgaGuestMemory *,const ET4K_ContextIo *,
                                         const PAL_VgaPortModel *,unsigned,rg_u8);
PAL_VgaGuestResult et4k_guest_port_write_indexed(PAL_VgaGuestMemory *,const ET4K_ContextIo *,
                                      const PAL_VgaPortModel *,unsigned,unsigned long);
#endif
