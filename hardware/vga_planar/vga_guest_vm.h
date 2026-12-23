#ifndef PAL_VGA_GUEST_VM_H
#define PAL_VGA_GUEST_VM_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_guest_profile.h"

/* OS-neutral per-VM dispatch. A platform owns allocation, VM identity,
 * trap/mapping policy and serialization. No physical fallback, implicit
 * clock sampling or instruction restart. Never copy a bound VM. */
typedef struct PAL_VgaGuestVm PAL_VgaGuestVm;
typedef struct PAL_VgaGuestBoardOps {
    PAL_VgaGuestResult (*check)(PAL_VgaGuestMemory *,const void *);
    PAL_VgaGuestMap (*decode)(const PAL_VgaGuestVm *,const PAL_VgaContextImage *,
                              rg_offset,int,PAL_VgaCpuRoute *);
    PAL_VgaGuestResult (*read)(PAL_VgaGuestMemory *,const void *,
                               const PAL_VgaPortModel *,unsigned,rg_u8 *);
    PAL_VgaGuestResult (*write)(PAL_VgaGuestMemory *,const void *,
                                const PAL_VgaPortModel *,unsigned,rg_u8);
    PAL_VgaGuestResult (*indexed)(PAL_VgaGuestMemory *,const void *,
                                  const PAL_VgaPortModel *,unsigned,unsigned long);
    /* Same binding and qualified startup seed. Compare private extensions
     * before interpreting the seed's text scanout layout. */
    int (*text_layout_matches)(const void *current,const void *seed);
} PAL_VgaGuestBoardOps;

struct PAL_VgaGuestVm {
    PAL_VgaGuestMemory memory;
    const PAL_VgaGuestProfile *profile;
    const PAL_VgaContextIo *binding;
    const PAL_VgaGuestBoardOps *ops;
    const void *board;
    PAL_VgaTiming timing;
    PAL_VgaPortModel ports;
    unsigned long timing_serial;
    unsigned numerator,denominator;
    rg_offset fraction;
    /* Optional synchronous observer of accepted video writes. No reentry.
     * Binding resets both fields. Reads and timing changes do not notify. */
    void (*written)(void *);
    void *written_cookie;
};

/* Bind only to the actual image belonging to slot.storage. Caller must
 * discard before detach/reuse. Base IBM binding must have no extension
 * callbacks; extended wrapper validates its own binding and profile.
 * No image or clock initialization is implied by binding. */
int pal_vga_guest_vm_bind_ibm(PAL_VgaGuestVm *,RG_VideoContext *,
                              PAL_VgaContextImage *,const PAL_VgaContextIo *);
int pal_vga_guest_vm_bind_board(PAL_VgaGuestVm *,RG_VideoContext *,
                  PAL_VgaContextImage *,const PAL_VgaContextIo *,
                  const PAL_VgaGuestProfile *,const PAL_VgaGuestBoardOps *,const void *);
void pal_vga_guest_vm_unbind(PAL_VgaGuestVm *);

/* Rebase only against a valid private snapshot with explicitly qualified
 * raster shape, phase and rate (character clocks per OS tick, rational
 * numerator/denominator in 1..65535). Fraction starts at zero.
 * Caller defines elapsed interval and scheduler pause policy; no wrap
 * guessing. A new snapshot requires a new rebase. */
PAL_VgaGuestResult pal_vga_guest_vm_rebase(PAL_VgaGuestVm *,
                   const PAL_VgaTimingProfile *,rg_offset,unsigned,unsigned);
PAL_VgaGuestResult pal_vga_guest_vm_advance(PAL_VgaGuestVm *,rg_offset);
/* Port byte IN/OUT or known atomic indexed word OUT only; no generic
 * width splitting, string I/O, memory words or partial instruction work. */
PAL_VgaGuestResult pal_vga_guest_vm_in(PAL_VgaGuestVm *,unsigned,unsigned,unsigned long *);
PAL_VgaGuestResult pal_vga_guest_vm_out(PAL_VgaGuestVm *,unsigned,unsigned,unsigned long);
PAL_VgaGuestResult pal_vga_guest_vm_read(PAL_VgaGuestVm *,rg_offset,rg_u8 *);
PAL_VgaGuestResult pal_vga_guest_vm_write(PAL_VgaGuestVm *,rg_offset,rg_u8);
#endif
