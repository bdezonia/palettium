/* SPDX-License-Identifier: Apache-2.0 */
/* Freestanding cdecl check of opaque DWORDs; do not dereference handles. */
#include <limits.h>
#ifdef __WATCOMC__
#define PAL_CALL __cdecl
#else
#define PAL_CALL
#endif

int PAL_CALL pal_sys_check(unsigned long queried, unsigned long incoming)
{
#if ULONG_MAX > 0xffffffffUL
    if (queried > 0xffffffffUL || incoming > 0xffffffffUL)
        return 1;
#endif
    if (queried == 0)
        return 1;
    return queried != incoming;
}
