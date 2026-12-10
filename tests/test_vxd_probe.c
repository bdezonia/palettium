/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include <limits.h>

int pal_probe_control(unsigned long message);
int pal_sys_check(unsigned long queried, unsigned long incoming);

int main(void)
{
    unsigned long event;
    for (event = 0; event < 256; ++event) {
        if (pal_probe_control(event) != 0)
            return 1;
    }
    if (pal_probe_control(ULONG_MAX) != 0)
        return 1;
    puts("PASS: stateless probe control accepts notifications without side effects");
    if (pal_sys_check(0, 0) == 0 ||
        pal_sys_check(1, 0) == 0 ||
        pal_sys_check(0, 1) == 0 ||
        pal_sys_check(0x12345678UL, 0x12345679UL) == 0 ||
        pal_sys_check(1, 1) != 0 ||
        pal_sys_check(0xffffffffUL, 0xffffffffUL) != 0)
        return 1;
#if ULONG_MAX > 0xffffffffUL
    if (pal_sys_check(ULONG_MAX, ULONG_MAX) == 0 ||
        pal_sys_check(1, ULONG_MAX) == 0 ||
        pal_sys_check(ULONG_MAX, 1) == 0)
        return 1;
#endif
    for (event = 1; event < 65536UL; ++event) {
        if (pal_sys_check(event, event) != 0 ||
            pal_sys_check(event, event ^ 0x10000UL) == 0)
            return 1;
    }
    puts("PASS: system VM probe accepts exact nonzero DWORD equality only");
    return 0;
}
