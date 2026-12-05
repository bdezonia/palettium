/* Driver diagnostics across startup, rendering and shutdown.
 * Uses only KERNEL _l* file APIs: no USER/GDI imports, no video writes.
 * C:\PALLOG.TXT is shared by the installed Palettium driver.
 * Failed logging is nonfatal; each marker is opened/written/closed to
 * survive aborts. Logging remains disabled in nested repaint callbacks.
 */
#include "pal_boottrace.h"
#if defined(PAL_WIN31_BOOTTRACE)
#include <windows.h>
static int pal_trace_started;
static const char pal_log_path[]="C:\\PALLOG.TXT";
#ifdef PAL_WIN31_NATIVE_REPAINT
volatile unsigned pal_boottrace_busy, pal_boottrace_suspended;
#endif
void pal_boottrace(const char *event)
{
    HFILE file;
    unsigned length=0;
    if (!event) return;
#ifdef PAL_WIN31_NATIVE_REPAINT
    if (pal_boottrace_busy || pal_boottrace_suspended) return;
    pal_boottrace_busy=1;
#endif
    if (!pal_trace_started) {
        pal_trace_started=1;
        file=_lcreat(pal_log_path,0);
    } else {
        file=_lopen(pal_log_path,OF_WRITE);
        if (file>=0) (void)_llseek(file,0L,2);
    }
    if (file>=0) {
        while (length<80u && event[length]) ++length;
        if (length) (void)_lwrite(file,event,length);
        (void)_lwrite(file,"\r\n",2u);
        (void)_lclose(file);
    }
#ifdef PAL_WIN31_NATIVE_REPAINT
    pal_boottrace_busy=0;
#endif
}
/* Keep the diagnostic independent of printf and additional runtime imports. */
void pal_boottrace_hex(const char *event, unsigned value)
{
    char message[80];
    static const char hex[]="0123456789ABCDEF";
    unsigned n=0,i;
    if (!event) return;
    while (n<73u && event[n]) { message[n]=event[n]; ++n; }
    message[n++]='=';
    for (i=0;i<4u;++i)
        message[n++]=hex[(value >> (12u-4u*i)) & 15u];
    message[n]=0;
    pal_boottrace(message);
}
#endif
