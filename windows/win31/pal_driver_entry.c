/* Win16 loader entry for the Palettium GDI staging module.
 * This file contains no card-specific code and no graphics assumptions.
 * PALSTAGE.DRV is NOT an installable display driver.
 */
#include <windows.h>
#include "pal_boottrace.h"

/* Driver objects use one large-code/far-data ABI. Never silently fall
 * back to near code or near data when changing native build flags. */
#if defined(__WATCOMC__) && !defined(__386__)
typedef char pal_native_far_code[(sizeof(void (*)(void))==4u)?1:-1];
typedef char pal_native_far_data[(sizeof(void *)==4u)?1:-1];
#endif

BOOL FAR PASCAL LibMain(HINSTANCE instance, WORD data_segment,
                        WORD heap_size, LPSTR command_line)
{
    (void)instance;
    (void)data_segment;
    (void)heap_size;
    (void)command_line;
    pal_boottrace("LIBMAIN OK");
#ifdef PAL_WIN31_S3
    pal_boottrace("PALETTIUM BUILD v0191 S3 TRIO64");
#else
    pal_boottrace("PALETTIUM BUILD v0191 ET4000AX");
#endif
    return TRUE;
}
