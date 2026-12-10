/* SPDX-License-Identifier: Apache-2.0 */
/* No state, hardware access, OS calls or CRT dependencies. The native
 * assembly adapter maps a nonzero result to carry set. Unknown events
 * are intentionally acknowledged, without claiming any services. */
#ifdef __WATCOMC__
#define PAL_CALL __cdecl
#else
#define PAL_CALL
#endif

int PAL_CALL pal_probe_control(unsigned long message)
{
    (void)message;
    return 0;
}
