/* Host gate/profile test of the actual S3 driver code, not native timing. */
#include <stdio.h>
#include <string.h>
#include "../windows/win31/palddi.c"
static DWORD flags=0x0c29;
static int diagnostic,accel;
static const char *vdd="vdds3764.386";
DWORD GetWinFlags(void) { return flags; }
int GetPrivateProfileInt(const char *section,const char *key,int fallback,const char *filename)
{
    (void)section; (void)filename;
    if (!strcmp(key,"S3Accel")) return accel;
    if (!strcmp(key,"VRAMKiB")) return 4096;
    if (!strcmp(key,"S3TrialEnable")) return 7641;
    if (!strcmp(key,"S3EnhancedStartup")) return 7642;
    if (diagnostic) {
        if (!strcmp(key,"CursorMailbox386") || !strcmp(key,"CursorTimer") ||
            !strcmp(key,"CursorScanBatch")) return 0;
        if (!strcmp(key,"RenderTrace") || !strcmp(key,"HangTrace")) return 1;
    }
    return fallback;
}
int GetPrivateProfileString(const char *section,const char *key,const char *fallback,
                            char *buffer,int size,const char *filename)
{
    const char *source=!strcmp(section,"386Enh")?vdd:"s3911grb.3gr";
    unsigned n=(unsigned)strlen(source);
    (void)key; (void)fallback; (void)filename;
    if (n>=(unsigned)size) n=(unsigned)size-1u;
    memcpy(buffer,source,n); buffer[n]=0;
    return (int)n;
}
void pal_boottrace(const char *event) { (void)event; }
void pal_boottrace_hex(const char *event,unsigned value) { (void)event; (void)value; }
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n",__LINE__,#x); return 1; } } while (0)
int main(void)
{
    CHECK(pal_win16_install_ready());
    CHECK(pal_win16_cursor.mailbox386 && pal_cursor_timer && pal_cursor_scan_batch);
    CHECK(!pal_render_trace && !pal_hang_trace && !pal_draw_trace);
    accel=1;
    CHECK(pal_win16_install_ready());
    accel=2;
    CHECK(!pal_win16_install_ready());
    accel=0;
    diagnostic=1;
    CHECK(pal_win16_install_ready());
    CHECK(!pal_win16_cursor.mailbox386 && !pal_cursor_timer && !pal_cursor_scan_batch);
    CHECK(pal_render_trace && pal_hang_trace);
    vdd="*vddvga"; diagnostic=0;
    CHECK(!pal_win16_install_ready());
    CHECK(!pal_win16_cursor.mailbox386 && !pal_cursor_timer && pal_render_trace);
    flags=0x0419;
    CHECK(pal_win16_install_ready());
    CHECK(!pal_win16_cursor.mailbox386 && pal_cursor_timer && pal_cursor_scan_batch);
    CHECK(!pal_render_trace && !pal_hang_trace && !pal_draw_trace);
    puts("PASS: S3 actual profile gate, shared diagnostics, defaults and refusal isolation");
    return 0;
}
