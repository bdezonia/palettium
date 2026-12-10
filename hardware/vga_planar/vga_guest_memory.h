#ifndef PAL_VGA_GUEST_MEMORY_H
#define PAL_VGA_GUEST_MEMORY_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_owner.h"
#include "vga_memory.h"

/* OS-neutral serialized private-byte service. Decoder reads ONLY the
 * saved image and immutable board capability, never real ports or
 * apertures. Sequential map has same latch/byte address. Routed
 * mapping is the narrower v0217 model. The adapter decides which
 * qualified cases it supports, not this ownership service. */
typedef enum PAL_VgaGuestMap {
    PAL_VGA_GUEST_UNMAPPED=0,
    PAL_VGA_GUEST_SEQUENTIAL,
    PAL_VGA_GUEST_ROUTED
} PAL_VgaGuestMap;
typedef PAL_VgaGuestMap (*PAL_VgaGuestDecode)(void *,const PAL_VgaContextImage *,
                                              rg_offset,int,PAL_VgaCpuRoute *);
typedef enum PAL_VgaGuestResult {
    PAL_VGA_GUEST_OK=0,
    PAL_VGA_GUEST_DENIED,
    PAL_VGA_GUEST_UNSUPPORTED,
    PAL_VGA_GUEST_IMAGE_FAULT
} PAL_VgaGuestResult;
typedef struct PAL_VgaGuestMemory {
    RG_VideoContext *slot;
    RG_VideoOwner *owner;
    void *storage_identity;
    PAL_VgaContextImage *image;
    PAL_VgaGuestDecode decode;
    void *cookie;
} PAL_VgaGuestMemory;

/* Bind after attaching the slot. Caller establishes that image is the
 * actual saved image belonging to slot.storage. Discard binding before
 * detach/reuse; no automatic lifecycle or concurrency management.
 * All calls, decode and backing operations remain serialized with
 * owner changes. Unsupported requests do not consume a guest event. */
int pal_vga_guest_memory_bind(PAL_VgaGuestMemory *,RG_VideoContext *,
                             PAL_VgaContextImage *,PAL_VgaGuestDecode,void *);
/* Shared gate for private services; no I/O. Fault may only be
 * called after a successful gate in the same serialized interval. */
PAL_VgaGuestResult pal_vga_guest_memory_check(PAL_VgaGuestMemory *);
PAL_VgaGuestResult pal_vga_guest_memory_fault(PAL_VgaGuestMemory *);
PAL_VgaGuestResult pal_vga_guest_memory_read(PAL_VgaGuestMemory *,rg_offset,rg_u8 *);
PAL_VgaGuestResult pal_vga_guest_memory_write(PAL_VgaGuestMemory *,rg_offset,rg_u8);
#endif
