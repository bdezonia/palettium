#ifndef PAL_ET4K_GUEST_VM_H
#define PAL_ET4K_GUEST_VM_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "et4k_guest_ports.h"
#include "vga_guest_vm.h"

/* Only the qualified 1MiB 86Box ET4000AX configuration; no KEY control. */
int et4k_guest_vm_bind(PAL_VgaGuestVm *,RG_VideoContext *,
                       PAL_VgaContextImage *,const ET4K_ContextIo *);
#endif
