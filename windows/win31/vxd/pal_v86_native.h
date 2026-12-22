#ifndef PAL_WIN31_V86_NATIVE_H
#define PAL_WIN31_V86_NATIVE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_v86_client.h"

/* Production-side native client service adapter. Only the actual
 * guarded page-router and PM API gateway are consumers. Same _CopyPageTable
 * and VMCB client/high-alias layout established by isolated PALRET.
 * No page reservation, guest mapping, multiplex API or D0 access.
 * The table is not a scope proof and must not be exposed to clients. */
int PAL_LIFE_CALL pal_vdd_os_client_pte(unsigned long,unsigned long *);
/* Serialized Sys_VM_Init and VM_Critical_Init. The session supplies a live roster
 * handle, which may differ from the currently scheduled VM. */
unsigned long pal_win31_v86_vm_high(unsigned long vm);
extern const PAL_Win31V86Io pal_win31_v86_native_io;
#endif
