#ifndef PAL_VGA_VM_STORAGE_INTERNAL_H
#define PAL_VGA_VM_STORAGE_INTERNAL_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_vm_storage.h"
/* Shared private checks for lifetime and separately linked publication. */
int pal_vga_storage_binding_valid(const PAL_VgaContextIo *,void *);
int pal_vga_storage_matches(const PAL_VgaVmStorage *,RG_VideoVmRef);
int pal_vga_storage_seed_eligible(const PAL_VgaVmStorage *,RG_VideoVmRef);
int pal_vga_storage_image_ready(const PAL_VgaContextImage *);
#endif
