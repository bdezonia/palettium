/* SPDX-License-Identifier: Apache-2.0 */
#include <windows.h>
#include "rgfx.h"
#include <assert.h>
#include <stdio.h>

/* Host syntax shim is supplied by the build recipe; test the actual
 * original DLL's logic, not a claimed Win16 ABI on a modern host. */
WORD FAR PASCAL PalettiumAbiProbe(void);
BOOL FAR PASCAL LibMain(HINSTANCE, WORD, WORD, LPSTR);

int main(void)
{
    WORD want = 0x000bu; /* byte, offset and operation-table checks */
    char cmd[] = "";
    if (sizeof(int) == 2) want |= 0x0004u;
    assert(PalettiumAbiProbe() == want);
    assert(LibMain(0, 0, 0, cmd) == TRUE);
    puts("PASS: original Win16 PALPROBE DLL source and ABI bitmask logic (host shim)");
    return 0;
}
