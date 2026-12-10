#ifndef PAL_VGA_GUEST_PORTS_H
#define PAL_VGA_GUEST_PORTS_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_guest_memory.h"

/* Private baseline VGA byte I/O, no physical I/O or clock reads.
 * A board adapter must establish ordinary six-bit DAC semantics.
 * Unknown commit behavior refuses DAC data writes. Status bits
 * come from an explicitly supplied VM timing source, NOT hardware.
 * An unsupported access is not consumed and leaves state unchanged. */
typedef enum PAL_VgaDacCommit {
    PAL_VGA_DAC_UNKNOWN=0,
    PAL_VGA_DAC_COMPONENT,
    PAL_VGA_DAC_TRIPLET
} PAL_VgaDacCommit;
typedef struct PAL_VgaPortModel {
    PAL_VgaDacCommit dac_commit;
    int (*status)(void *,const PAL_VgaRegisterState *,unsigned,rg_u8 *);
    void *cookie;
} PAL_VgaPortModel;

/* Operates on the existing captured register image and AC/DAC
 * access shadow; no duplicate selector or palette state. Caller
 * establishes serialization and image ownership. Return nonzero
 * only if event consumed. Timing changes, reset, hidden DAC modes,
 * undefined ports/directions and extension registers refused.
 * Pure status callback receives the exact guest register image;
 * must not mutate image or consult hardware. */
int pal_vga_port_read(PAL_VgaRegisterState *,PAL_VgaAccessState *,
                      const PAL_VgaPortModel *,unsigned,rg_u8 *);
int pal_vga_port_write(PAL_VgaRegisterState *,PAL_VgaAccessState *,
                       const PAL_VgaPortModel *,unsigned,rg_u8);
/* Known adjacent index/data word OUT only: low byte selects index,
 * high byte writes data. Both accepted or neither consumed. */
int pal_vga_port_write_indexed(PAL_VgaRegisterState *,PAL_VgaAccessState *,
                               const PAL_VgaPortModel *,unsigned,unsigned long);
int pal_vga_port_ready(const PAL_VgaRegisterState *,const PAL_VgaAccessState *);

/* Same private grant and fault boundary as byte memory service. */
PAL_VgaGuestResult pal_vga_guest_port_read(PAL_VgaGuestMemory *,const PAL_VgaPortModel *,
                                            unsigned,rg_u8 *);
PAL_VgaGuestResult pal_vga_guest_port_write(PAL_VgaGuestMemory *,const PAL_VgaPortModel *,
                                             unsigned,rg_u8);
PAL_VgaGuestResult pal_vga_guest_port_write_indexed(PAL_VgaGuestMemory *,
                                      const PAL_VgaPortModel *,unsigned,unsigned long);
#endif
