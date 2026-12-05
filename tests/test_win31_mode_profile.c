/* Test the actual Win16 profile planner: no hardware or native ABI. */
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include "pal_et4k_win16.h"
#include "pal_vdd.h"
static DWORD flags=0x0c29;
static unsigned vram=512, requested, planar, key=4402, hook=4403, repaint=4404, runtime=2;
static const char *display="VDDTLI4.386", *grab="V7VGA.3GR";
DWORD GetWinFlags(void) { return flags; }
int GetPrivateProfileInt(const char *section,const char *name,int fallback,const char *file)
{
    (void)section; (void)file;
    if (!strcmp(name,"VRAMKiB")) return vram;
    if (!strcmp(name,"Experimental800")) return requested;
    if (!strcmp(name,"Experimental16")) return planar;
    if (!strcmp(name,"EnhancedStartup")) return key;
    if (!strcmp(name,"EnhancedHook")) return hook;
    if (!strcmp(name,"EnhancedRepaint")) return repaint;
    if (!strcmp(name,"EnhancedRuntime")) return runtime;
    return fallback;
}
int GetPrivateProfileString(const char *section,const char *name,const char *fallback,
    char *dest,int size,const char *file)
{
    const char *s=!strcmp(section,"386Enh")?display:grab;
    unsigned n=(unsigned)strlen(s);
    (void)name; (void)fallback; (void)file;
    if (n>=(unsigned)size) n=(unsigned)size-1u;
    memcpy(dest,s,n); dest[n]=0;
    return (int)n;
}
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL profile:%d %s\n",__LINE__,#x); return 1; } } while (0)
int main(void)
{
    PAL_ET4KPlan p;
    CHECK(pal_win16_et4k_profile_plan(&p) && p.mode.width==640 && p.mode.height==480);
    requested=1;
    CHECK(pal_win16_et4k_profile_plan(&p) && p.mode.width==800 &&
          p.mode.height==600 && p.mode.format==RG_FMT_INDEX8 &&
          p.bios_mode==0x30 && p.framebuffer_bytes==480000UL && !p.can_enable &&
          p.vdd_assessment==PAL_VDD_UNVERIFIED);
    requested=2; CHECK(!pal_win16_et4k_profile_plan(&p)); requested=1;
    vram=256; CHECK(!pal_win16_et4k_profile_plan(&p));
    vram=1024; CHECK(!pal_win16_et4k_profile_plan(&p)); vram=512;
    flags=0x0c19; CHECK(!pal_win16_et4k_profile_plan(&p)); flags=0x0c29;
    display="*vddvga"; CHECK(!pal_win16_et4k_profile_plan(&p)); display="VDDTLI4.386";
    grab="VGA.3GR"; CHECK(!pal_win16_et4k_profile_plan(&p)); grab="V7VGA.3GR";
    key=0; CHECK(!pal_win16_et4k_profile_plan(&p)); key=4402;
    hook=0; CHECK(!pal_win16_et4k_profile_plan(&p)); hook=4403;
    repaint=0; CHECK(!pal_win16_et4k_profile_plan(&p)); repaint=4404;
    runtime=0; CHECK(!pal_win16_et4k_profile_plan(&p));
    runtime=1; CHECK(!pal_win16_et4k_profile_plan(&p)); runtime=2;
    requested=0; CHECK(pal_win16_et4k_profile_plan(&p) && p.bios_mode==0x2e);
    planar=1; CHECK(pal_win16_et4k_profile_plan(&p) && p.bios_mode==0x12 &&
        p.mode.format==RG_FMT_INDEX4 && p.mode.width==640 && p.mode.height==480 &&
        p.framebuffer_bytes==153600UL && !p.can_enable);
    requested=1; CHECK(!pal_win16_et4k_profile_plan(&p)); requested=0;
    planar=2; CHECK(!pal_win16_et4k_profile_plan(&p)); planar=1;
    vram=256; CHECK(!pal_win16_et4k_profile_plan(&p)); vram=512;
    flags=0x0c19; CHECK(!pal_win16_et4k_profile_plan(&p)); flags=0x0c29;
    display="*vddvga"; CHECK(!pal_win16_et4k_profile_plan(&p)); display="VDDTLI4.386";
    runtime=1; CHECK(!pal_win16_et4k_profile_plan(&p)); runtime=2;
    puts("PASS: explicit planar profile, conflict refusal, Enhanced OEM gate");
    puts("PASS: actual Win16 profile default, explicit mode 30h and fail-closed OEM/VRAM/runtime keys");
    return 0;
}
