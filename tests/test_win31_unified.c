/* Host-only execution of the actual combined driver's profile gate.
 * Linker garbage collection discards unrelated Win16 DDI functions.
 * This does not emulate a native driver, selector or interrupt. */
#include <stdio.h>
#include <string.h>
#include "../windows/win31/palddi.c"
static DWORD flags;
static unsigned vram,trial,startup,hook,repaint;
static int render_trace=-1,hang_trace=-1,cursor_timer=-1,scan_batch=-1;
static const char *vdd,*grabber;
static unsigned enhanced_reads;
static int pixel_trace=-1,op_trace=-1;
static int enh_runtime=-1,mailbox386=-1,mask_trace=-1,control_trace=-1,save_trace=-1,draw_trace=-1;
volatile unsigned pal_boottrace_busy,pal_boottrace_suspended;
DWORD GetWinFlags(void) { return flags; }
int GetPrivateProfileInt(const char *section,const char *key,int fallback,const char *filename)
{
    (void)section; (void)filename;
    if (!strcmp(key,"VRAMKiB")) return vram;
    if (!strcmp(key,"TrialEnable")) return trial;
    if (!strcmp(key,"RenderTrace")) return render_trace<0?fallback:render_trace;
    if (!strcmp(key,"HangTrace")) return hang_trace<0?fallback:hang_trace;
    if (!strcmp(key,"CursorTimer")) return cursor_timer<0?fallback:cursor_timer;
    if (!strcmp(key,"CursorScanBatch")) return scan_batch<0?fallback:scan_batch;
    if (!strcmp(key,"CursorMailbox386")) return mailbox386<0?fallback:mailbox386;
    if (!strcmp(key,"MaskTrace")) return mask_trace<0?fallback:mask_trace;
    if (!strcmp(key,"ControlTrace")) return control_trace<0?fallback:control_trace;
    if (!strcmp(key,"SaveTrace")) return save_trace<0?fallback:save_trace;
    if (!strcmp(key,"DrawColorTrace")) return draw_trace<0?fallback:draw_trace;
    if (!strcmp(key,"PixelTrace")) return pixel_trace<0?fallback:pixel_trace;
    if (!strcmp(key,"OpTrace")) return op_trace<0?fallback:op_trace;
    ++enhanced_reads;
    if (!strcmp(key,"EnhancedRuntime")) return enh_runtime<0?fallback:enh_runtime;
    if (!strcmp(key,"EnhancedStartup")) return startup;
    if (!strcmp(key,"EnhancedHook")) return hook;
    if (!strcmp(key,"EnhancedRepaint")) return repaint;
    return fallback;
}
int GetPrivateProfileString(const char *section,const char *key,const char *fallback,char *buffer,int size,const char *filename)
{
    const char *source=!strcmp(section,"386Enh") ? vdd : grabber;
    unsigned n=(unsigned)strlen(source);
    (void)key; (void)fallback; (void)filename;
    ++enhanced_reads;
    if (n>=(unsigned)size) n=(unsigned)size-1u;
    memcpy(buffer,source,n); buffer[n]=0;
    return (int)n;
}
void pal_boottrace(const char *event) { (void)event; }
void pal_boottrace_hex(const char *event,unsigned value) { (void)event; (void)value; }
/* Route-level stubs: observe calls, not hardware or ABI correctness. */
static unsigned queries,installs,removes,resolves,ports,starts,stops,last_auth;
static int plan_assessment;
static unsigned profile800,profile16,planar_starts,planar_fail;
static unsigned selector=0x3b;
static unsigned hook_status=1;
static unsigned fg;
static void fake_repaint(void) { }
HMODULE GetModuleHandle(const char *name) { (void)name; ++resolves; return 1; }
FARPROC GetProcAddress(HMODULE module,const char *name)
{ (void)module; (void)name; return fake_repaint; }
void *paldiag_test_mk_fp(unsigned seg,unsigned off)
{ static PAL_BITMAP16 ordinal; (void)seg; (void)off; return &ordinal; }
unsigned pal_win16_vdd_selector(void) { ++queries; return selector; }
unsigned PAL_HOOK_CALL pal_hook_install(void) { ++installs; return hook_status; }
unsigned PAL_HOOK_CALL pal_hook_remove(void) { ++removes; return 1; }
unsigned PAL_HOOK_CALL pal_hook_read(unsigned index)
{ return index==PAL_HOOK_QUERY ? 1u : index==PAL_HOOK_FG ? fg : 0u; }
int pal_win16_et4k_profile_plan(PAL_ET4KPlan *p)
{ memset(p,0,sizeof(*p)); p->vdd_assessment=plan_assessment;
  p->configured_bytes=(unsigned long)vram*1024UL;
  p->status=PAL_ET4K_PLAN_OK;
  p->mode.format=profile16?RG_FMT_INDEX4:RG_FMT_INDEX8;
  p->framebuffer_bytes=profile16?153600UL:profile800?480000UL:307200UL;
  p->mode.width=profile800?800:640;
  p->mode.height=profile800?600:vram==256?400:480;
  p->bios_mode=profile16?0x12:profile800?0x30:vram==256?0x2f:0x2e;
  return 1; }
int pal_et4k_plan_capability(PAL_GDIINFO *i,const PAL_ET4KPlan *p)
{ memset(i,0,sizeof(*i)); i->dpHorzRes=(PAL_S16)p->mode.width;
  i->dpVertRes=(PAL_S16)p->mode.height; i->dpBitsPixel=profile16?1:8;
  i->dpPlanes=profile16?4:1; return 1; }
int pal_win16_et4k_port(PAL_Win16ET4K *a,ET4K_Port *p)
{ (void)a; memset(p,0,sizeof(*p)); ++ports; return 1; }
PAL_U32 pal_ddi_far_token(PAL_U16 seg,PAL_U16 off)
{ (void)seg; (void)off; return 1; }
int pal_screen_host_gdi_snapshot(PAL_ScreenHost *h,PAL_U32 token,PAL_PDEVICE *p)
{ (void)h; (void)token; memset(p,0,sizeof(*p)); return 1; }
void pal_cursor16_bind(PAL_Cursor16 *c,RG_Device *d) { c->screen=d; }
void pal_cursor16_unbind(PAL_Cursor16 *c) { c->screen=0; }
int pal_cursor16_try_hold_idle(PAL_Cursor16 *c)
{ if (!c->screen || c->composing || c->draw_depth) return 0;
  c->draw_depth=1; return 1; }
int pal_et4k_session_start_published(PAL_ET4KSession *s,ET4K_Port p,
    const PAL_ET4KPlan *plan,PAL_U32 token,PAL_ET4KPublish publish,
    void *ctx,int auth)
{ (void)p; (void)plan; ++starts; last_auth=auth;
  s->host.ddi.screen_token=token; return publish(ctx,&s->host.pdevice); }
void pal_et4k_session_stop(PAL_ET4KSession *s)
{ s->host.running=0; ++stops; }
void pal_win16_planar_port(const ET4K_Port *base,PAL_VgaPlanarPort *p)
{ (void)base; memset(p,0,sizeof(*p)); }
void pal_vga_planar_setup(PAL_VgaPlanarHardware *card,PAL_VgaPlanarPort p,unsigned long bytes)
{ (void)card; (void)p; (void)bytes; }
void pal_vga_planar_make_hardware(PAL_VgaPlanarHardware *card,RG_Hardware *hw)
{ (void)card; (void)hw; }
int pal_screen_host_start_mode(PAL_ScreenHost *h,RG_Hardware *hw,unsigned w,unsigned ht,
    RG_PixelFormat fmt,PAL_U32 token,PAL_ScreenPublish fn,void *ctx)
{
    (void)hw; (void)fn; (void)ctx; ++planar_starts;
    if(planar_fail || w!=640u || ht!=480u || fmt!=RG_FMT_INDEX4) return 0;
    h->device.surface.format=fmt; h->running=1; h->ddi.screen_token=token;
    return 1;
}
void pal_screen_host_stop(PAL_ScreenHost *h) { h->running=0; ++stops; }
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); return 1; } } while (0)
int main(void)
{
    unsigned f;
    PAL_PDEVICE dest;
    vram=512; trial=4401; startup=4402; hook=4403; repaint=4404;
    vdd="VDDTLI4.386"; grabber="V7VGA.3GR";
    for (f=0; f<64; ++f) {
        flags=f; enhanced_reads=0;
        CHECK(pal_win16_install_ready()==((f&0x31u)==0x11u || (f&0x31u)==0x21u));
        CHECK(PAL_ENH_ACTIVE==((f&0x31u)==0x21u));
        CHECK((enhanced_reads!=0)==PAL_ENH_ACTIVE);
    }
    flags=0x0c19; vram=256; startup=hook=repaint=0;
    vdd="*vddvga"; grabber="VGA.3GR"; enhanced_reads=0;
    CHECK(pal_win16_install_ready() && !PAL_ENH_ACTIVE && !enhanced_reads);
    trial=0; CHECK(!pal_win16_install_ready());
    trial=4401; vram=512; CHECK(pal_win16_install_ready());
    vram=1024; CHECK(!pal_win16_install_ready());
    flags=0x0c29; vram=512; trial=0;
    vdd="VDDTLI4.386"; grabber="V7VGA.3GR";
    CHECK(!pal_win16_install_ready());
    startup=4402; CHECK(!pal_win16_install_ready());
    hook=4403; CHECK(!pal_win16_install_ready());
    repaint=4404; CHECK(pal_win16_install_ready() && PAL_ENH_ACTIVE);
    pal_active_host=&pal_native_session.host; flags=0x0c19;
    CHECK(!pal_win16_install_ready() && PAL_ENH_ACTIVE);
    pal_active_host=0; flags=0x0c29;
    vram=256; CHECK(!pal_win16_install_ready());
    vram=1024; CHECK(!pal_win16_install_ready());
    vram=512; vdd="*vddvga"; CHECK(!pal_win16_install_ready());
    vdd="VDDTLI4.386"; grabber="VGA.3GR"; CHECK(!pal_win16_install_ready());
    grabber="V7VGA.3GR"; CHECK(pal_win16_install_ready());
    puts("PASS: actual unified activation gate, mode isolation and all 64 low flag combinations");
    /* Standard does not depend on VDD discovery, resolve USER or install
     * a hook, even when the Enhanced profile keys are also present. */
    flags=0x0c19; vram=256; trial=4401; selector=0;
    CHECK(pal_win16_install_ready());
    plan_assessment=PAL_VDD_UNVERIFIED;
    CHECK(!pal_win16_activate(&dest) && !ports && !starts);
    plan_assessment=PAL_VDD_NOT_ENHANCED;
    CHECK(pal_win16_activate(&dest) && last_auth==PAL_ET4K_AUTH_STANDARD);
    CHECK(ports==1 && starts==1 && !queries && !installs && !resolves);
    CHECK(!pal_repaint.armed && !pal_hook_recovery_enabled);
    Disable(&dest);
    CHECK(stops==1 && !removes && !pal_active_host);
    flags=0x0c29; vram=512;
    CHECK(pal_win16_install_ready());
    CHECK(!pal_win16_activate(&dest) && queries==0 && ports==1);
    plan_assessment=PAL_VDD_UNVERIFIED;
    CHECK(!pal_win16_activate(&dest) && queries==1 && ports==1);
    selector=0x3b;
    CHECK(pal_win16_activate(&dest) && last_auth==PAL_ET4K_AUTH_ENH_STARTUP);
    CHECK(ports==2 && starts==2 && queries==3 && installs==1 && resolves==1);
    CHECK(pal_repaint.armed && pal_hook_recovery_enabled);
    Disable(&dest);
    CHECK(stops==2 && removes==1 && !pal_active_host && !pal_repaint.armed);
    /* No stale hook/repaint state from Enhanced on a fresh Standard route. */
    flags=0x0c19; plan_assessment=PAL_VDD_NOT_ENHANCED;
    CHECK(pal_win16_install_ready() && pal_win16_activate(&dest));
    CHECK(queries==3 && installs==1 && resolves==1 && !pal_hook_recovery_enabled);
    Disable(&dest); CHECK(removes==1 && stops==3);
    /* Missing optional keys select the exact v0096 runtime-validated
     * settings. Explicit diagnostic overrides still work. */
    CHECK(pal_win16_install_ready() && !pal_render_trace && !pal_hang_trace);
    CHECK(pal_cursor_timer && pal_cursor_scan_batch && !pal_win16_cursor.mailbox386);
    flags=0x0c29;
    CHECK(pal_win16_install_ready() && PAL_ENH_ACTIVE && PAL_ENH_RUNTIME==2u);
    CHECK(pal_cursor_timer && pal_cursor_scan_batch && pal_win16_cursor.mailbox386);
    CHECK(!pal_render_trace && !pal_hang_trace);
    flags=0x0c19;
    CHECK(pal_win16_install_ready() && !pal_win16_cursor.mailbox386);
    CHECK(!pal_mask_trace && !pal_control_trace && !pal_save_trace && pal_draw_trace);
    CHECK(!pal_pixel_trace && !pal_op_trace);
    op_trace=1;
    CHECK(pal_win16_install_ready() && pal_op_trace && !PAL_ENH_ACTIVE);
    op_trace=-1;
    CHECK(pal_win16_install_ready() && !pal_op_trace);
    pixel_trace=1;
    CHECK(pal_win16_install_ready() && pal_pixel_trace && !PAL_ENH_ACTIVE);
    pixel_trace=-1;
    CHECK(pal_win16_install_ready() && !pal_pixel_trace);
    mask_trace=1; control_trace=1; save_trace=1; draw_trace=0;
    CHECK(pal_win16_install_ready() && pal_mask_trace && pal_control_trace && pal_save_trace && !pal_draw_trace);
    mask_trace=control_trace=save_trace=draw_trace=-1;
    CHECK(pal_win16_install_ready() && !pal_mask_trace && !pal_control_trace && !pal_save_trace && pal_draw_trace);
    puts("PASS: absent diagnostic keys choose mode-specific defaults plus bounded draw-color trace");
    render_trace=0;
    CHECK(pal_win16_install_ready() && !pal_render_trace && !pal_hang_trace);
    CHECK(pal_win16_activate(&dest));
    Disable(&dest);
    hang_trace=1;
    CHECK(pal_win16_install_ready() && !pal_render_trace && pal_hang_trace);
    hang_trace=0; render_trace=1;
    CHECK(pal_win16_install_ready() && pal_render_trace && !pal_hang_trace);
    CHECK(pal_cursor_timer);
    cursor_timer=0; CHECK(pal_win16_install_ready() && !pal_cursor_timer);
    cursor_timer=1; CHECK(pal_win16_install_ready() && pal_cursor_timer);
    CHECK(pal_cursor_scan_batch);
    scan_batch=0; CHECK(pal_win16_install_ready() && !pal_cursor_scan_batch && pal_cursor_timer);
    scan_batch=1; CHECK(pal_win16_install_ready() && pal_cursor_scan_batch && pal_cursor_timer);
    puts("PASS: scan batching profile independently defaults on and can be disabled");
    puts("PASS: cursor timer diagnostic profile defaults on and can be disabled");
    puts("PASS: quiet rendering profile preserves unified activation and shutdown");
    /* Same binary and native mode gate, but no Enhanced callbacks or
     * vector installation at level zero; level one installs the passive
     * observer without resolving/arming USER. No DOS switch is promised. */
    CHECK(!pal_win16_cursor.mailbox386);
    mailbox386=1;
    CHECK(pal_win16_install_ready() && !pal_win16_cursor.mailbox386);
    flags=0x0c29;
    CHECK(pal_win16_install_ready() && pal_win16_cursor.mailbox386);
    mailbox386=0;
    CHECK(pal_win16_install_ready() && !pal_win16_cursor.mailbox386);
    puts("PASS: 386 mailbox default and override are restricted to the Enhanced route");
    flags=0x0c29; plan_assessment=PAL_VDD_UNVERIFIED;
    queries=installs=removes=resolves=0;
    enh_runtime=3; CHECK(!pal_win16_install_ready());
    enh_runtime=0; CHECK(pal_win16_install_ready());
    CHECK(pal_win16_activate(&dest) && PAL_ENH_ACTIVE);
    CHECK(queries==1 && !installs && !resolves && !pal_repaint.armed);
    CHECK(!pal_hook_recovery_enabled && !pal_hook_live_enabled);
    f=pal_repaint.disables;
    UserRepaintDisable(1); pal_native_repaint_event();
    CHECK(pal_repaint.disables==f && !pal_repaint.calls);
    Disable(&dest); CHECK(!removes && !pal_active_host);
    enh_runtime=1; CHECK(pal_win16_install_ready());
    CHECK(pal_win16_activate(&dest));
    CHECK(queries==3 && installs==1 && !resolves && !pal_repaint.armed);
    CHECK(pal_hook_recovery_enabled && pal_hook_live_enabled);
    UserRepaintDisable(1); pal_native_repaint_event();
    CHECK(pal_repaint.disables==f && !pal_repaint.calls);
    Disable(&dest); CHECK(removes==1 && !pal_active_host);
    enh_runtime=2; CHECK(pal_win16_install_ready());
    CHECK(pal_win16_activate(&dest));
    CHECK(queries==5 && installs==2 && resolves==1 && pal_repaint.armed);
    UserRepaintDisable(1); CHECK(pal_repaint.disables==f+1);
    UserRepaintDisable(0);
    Disable(&dest); CHECK(removes==2 && !pal_active_host);
    puts("PASS: same-binary Enhanced startup-only/passive/native routing and callbacks");
    {
        PAL_GDIINFO info;
        unsigned old_ports=ports, old_queries=queries;
        profile800=1;
        CHECK(!pal_win16_activate(&dest) && ports==old_ports && queries==old_queries);
        CHECK(Enable(&info,1,0,0,0)==sizeof(info));
        CHECK(info.dpHorzRes==800 && info.dpVertRes==600);
        profile800=0;
        CHECK(!pal_win16_activate(&dest) && ports==old_ports && queries==old_queries);
        profile800=1;
        CHECK(pal_win16_activate(&dest) && last_auth==PAL_ET4K_AUTH_ENH_800 &&
              pal_native_adapter.allow_800);
        Disable(&dest);
        profile800=0;
        CHECK(Enable(&info,1,0,0,0)==sizeof(info));
        CHECK(info.dpHorzRes==640 && info.dpVertRes==480);
        CHECK(pal_win16_activate(&dest) && last_auth==PAL_ET4K_AUTH_ENH_STARTUP &&
              !pal_native_adapter.allow_800);
        Disable(&dest);
        puts("PASS: actual unified GDIINFO/activation mode consistency, separate permit and reset to default");
    }
    {
        PAL_GDIINFO info;
        unsigned old_ports=ports,old_installs=installs;
        profile16=1; CHECK(!pal_win16_activate(&dest) && ports==old_ports);
        CHECK(Enable(&info,1,0,0,0)==sizeof(info));
        CHECK(info.dpBitsPixel==1 && info.dpPlanes==4);
        profile16=0; CHECK(!pal_win16_activate(&dest) && ports==old_ports);
        profile16=1; planar_fail=1;
        CHECK(!pal_win16_activate(&dest) && planar_starts==1 && !pal_active_host &&
              installs==old_installs);
        planar_fail=0;
        CHECK(pal_win16_activate(&dest) && planar_starts==2 && pal_active_host &&
              pal_active_host->device.surface.format==RG_FMT_INDEX4);
        Disable(&dest); CHECK(!pal_active_host && !pal_native_session.host.running);
        puts("PASS: actual opt-in 16-color Enable/Disable route, advertised mismatch and rollback");
    }
    puts("PASS: actual unified activate/Disable dispatch with mocked platform services");
    return 0;
}
