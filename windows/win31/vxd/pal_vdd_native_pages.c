/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_native_pages.h"
#include <limits.h>
static unsigned long allocate(void *cookie,unsigned long pages,rg_u8 **out)
{
    rg_u8 *linear=0,*verified=0;
    unsigned long h,n,a;
    if(!out) return 0;
    *out=0;
    if(cookie || !pages || pages>0xfffffUL) return 0;
    h=pal_mem_native_allocate(0,pages,&linear);
    if(!h) return 0;
    n=pal_mem_native_info(0,h,&verified);
    a=(unsigned long)linear;
    if(n==pages && verified==linear && a && !(a&4095UL) &&
       a<=ULONG_MAX-(pages*4096UL-1UL))
        *out=linear;
    return h;
}
static int release(void *cookie,unsigned long h)
{
    return !cookie && h && pal_mem_native_free(0,h);
}
const PAL_Win31PageServices pal_win31_vdd_native_pages={0,allocate,release};
