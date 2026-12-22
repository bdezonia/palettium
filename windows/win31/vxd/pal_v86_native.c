/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_v86_native.h"
#include "pal_vdd_fence.h"

/* Actual current VMM handle, never guest-supplied flat memory.
 * The shared binding checks candidate frame address, writable
 * PTE endpoints and code/low/high aliases before dereference. */
static unsigned long PAL_LIFE_CALL locate(unsigned long vm,unsigned long *high)
{
    const volatile unsigned long *cb;
    if(!high || !vm || vm>0xfffffff3UL || (vm&3UL) ||
       vm!=pal_vdd_sched_current() || pal_vdd_sched_reentry()) return 0;
    cb=(const volatile unsigned long *)vm;
    *high=cb[1];
    return cb[2];
}
unsigned long pal_win31_v86_vm_high(unsigned long vm)
{
    const volatile unsigned long *cb;
    if(!vm || vm>0xfffffff8UL || (vm&3UL) || pal_vdd_sched_reentry()) return 0;
    cb=(const volatile unsigned long *)vm;
    return cb[1];
}
static rg_u8 PAL_LIFE_CALL read_byte(unsigned long a)
{
    return *(const volatile rg_u8 *)a;
}
static void PAL_LIFE_CALL write_dword(unsigned long a,unsigned long v)
{
    *(volatile unsigned long *)a=v;
}
const PAL_Win31V86Io pal_win31_v86_native_io={
    pal_vdd_sched_current,locate,pal_vdd_os_client_pte,read_byte,write_dword
};
