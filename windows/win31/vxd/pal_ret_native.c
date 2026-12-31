/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_ret_probe.h"

unsigned long PAL_LIFE_CALL pal_ret_native_frame_address(PAL_QueryFrame *f)
{
    return (unsigned long)f;
}
rg_u8 PAL_LIFE_CALL pal_ret_native_read(unsigned long a)
{
    return *(const volatile rg_u8 *)a;
}
void PAL_LIFE_CALL pal_ret_native_write(unsigned long a,rg_u8 v)
{
    *(volatile rg_u8 *)a=v;
}
void PAL_LIFE_CALL pal_ret_native_write32(unsigned long a,unsigned long v)
{
    *(volatile unsigned long *)a=v;
}
unsigned long PAL_LIFE_CALL pal_ret_native_status(unsigned long vm)
{
    if(!vm || (vm&3UL) || vm!=pal_ret_native_current()) return 0xffffffffUL;
    return *(const volatile unsigned long *)vm;
}
/* VM handle from the current VM service, not a guest-provided address.
 * Callers validate the returned frame extent and high alias before use. */
unsigned long PAL_LIFE_CALL pal_ret_native_client(unsigned long vm,unsigned long *high)
{
    const volatile unsigned long *cb;
    if(!vm || vm!=pal_ret_native_current() || vm>0xfffffff3UL || (vm&3UL)) return 0;
    cb=(const volatile unsigned long *)vm;
    *high=cb[1];
    return cb[2];
}
