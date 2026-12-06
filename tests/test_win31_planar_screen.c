/* Staged Win16 screen lifecycle using actual generic VGA backend and
 * independent DOS register/plane simulation (not a native DDI test). */
#include <stdio.h>
#include <string.h>
#include "dos.h"
#include "conio.h"
#include "pal_planar_screen.h"
#include "pal_ddi_target.h"
#include "vga_planar_hw.h"

#define CHECK(c) do {if(!(c)) {fprintf(stderr,"FAIL %d %s\n",__LINE__,#c); return 1;}} while(0)
#define TOKEN 0x12340042UL
int test_planar_targets(PAL_DDISession *,PAL_U32);
int test_index8_targets(void);
static RG_Device *screen_lookup(void *ctx,PAL_U32 token)
{ return pal_planar_screen_device((PAL_PlanarScreen *)ctx,token); }
void mock_planar_direction(unsigned);
unsigned char mock_planar_read(unsigned);
void mock_planar_write(unsigned,unsigned char);
typedef struct Fixture {
    PAL_PlanarScreen *screen;
    RG_Hardware *hw;
    PAL_PDEVICE published;
    unsigned calls,attempts,restores,bad,accesses;
    int refuse;
} Fixture;

static unsigned bios_mode(void)
{
    union REGS r;
    memset(&r,0,sizeof r); r.h.ah=0x0f; int86(0x10,&r,&r); return r.h.al;
}
static void bios_set(unsigned mode)
{
    union REGS r;
    memset(&r,0,sizeof r); r.h.al=(unsigned char)mode; int86(0x10,&r,&r);
}
static int set_mode(void *ctx)
{
    Fixture *f=(Fixture *)ctx;
    ++f->attempts; bios_set(0x12); return bios_mode()==0x12;
}
static void restore(void *ctx)
{
    Fixture *f=(Fixture *)ctx;
    if(pal_planar_screen_device(f->screen,TOKEN)) ++f->bad;
    ++f->restores; bios_set(3);
}
static rg_u8 io_in(void *ctx,unsigned port)
{
    ++((Fixture *)ctx)->accesses; return (rg_u8)inp(port);
}
static void io_out(void *ctx,unsigned port,rg_u8 v)
{
    ++((Fixture *)ctx)->accesses; outp(port,v);
}
static rg_u8 mem_read(void *ctx,unsigned addr)
{
    ++((Fixture *)ctx)->accesses;
    return mock_planar_read(addr);
}
static void mem_write(void *ctx,unsigned addr,rg_u8 v)
{
    ++((Fixture *)ctx)->accesses;
    mock_planar_write(addr,v);
}
static int publish(void *ctx,const PAL_PDEVICE *image)
{
    Fixture *f=(Fixture *)ctx;
    ++f->calls;
    if(!pal_planar_pd_valid(image) || image->state!=PAL_PD_ACTIVE ||
       !pal_pd_valid(image) || bios_mode()!=0x12 ||
       pal_planar_screen_device(f->screen,TOKEN) ||
       pal_planar_screen_start(f->screen,f->hw,TOKEN,publish,f)) ++f->bad;
    if(f->refuse) return 0;
    f->published=*image;
    return 1;
}

/* A hardware backend claiming success but returning wrong format or
 * pitch must be closed before calling the publication callback. */
static int wrong_init(void *ctx) { (void)ctx; return 1; }
static int wrong_mode(void *ctx,RG_Mode *mode)
{
    Fixture *f=(Fixture *)ctx;
    ++f->attempts;
    mode->format=RG_FMT_INDEX8; mode->stride=640; mode->capacity=307200;
    return 1;
}
static void wrong_stop(void *ctx) { ++((Fixture *)ctx)->restores; }
static rg_u8 wrong_read(void *ctx,rg_offset off)
{ (void)off; ++((Fixture *)ctx)->bad; return 0; }
static void wrong_write(void *ctx,rg_offset off,rg_u8 val)
{ (void)off; (void)val; ++((Fixture *)ctx)->bad; }

static unsigned oracle(unsigned rop,unsigned pen,unsigned old)
{
    unsigned bit,r=0;
    for(bit=0;bit<4u;++bit)
        if((rop-1u)&(1u<<((((pen>>bit)&1u)*2u)+((old>>bit)&1u))))
            r|=1u<<bit;
    return r;
}
int main(void)
{
    static const PAL_U32 rgb[16]={
        0x000000,0x000080,0x008000,0x008080,0x800000,0x800080,0x808000,0x808080,
        0xc0c0c0,0x0000ff,0x00ff00,0x00ffff,0xff0000,0xff00ff,0xffff00,0xffffff
    };
    PAL_PlanarScreen screen;
    PAL_VgaPlanarHardware card;
    PAL_VgaPlanarPort io;
    RG_Hardware hw,wrong;
    Fixture f;
    PAL_GDIINFO info;
    PAL_PDEVICE pd,before,snapshot;
    PAL_U32 physical,logical,value;
    unsigned n,rop,src,dst,accesses;
    int found;
    PAL_DDITarget stopped;
    PAL_DDISession session;
    memset(&screen,0,sizeof screen); memset(&f,0,sizeof f);
    memset(&f.published,0xa5,sizeof f.published);
    before=f.published; f.screen=&screen; f.hw=&hw;

    CHECK(pal_planar_pd_prepare(&pd,640,480,320));
    CHECK(sizeof(pd)==20 && pd.bpp==4 && pd.state==PAL_PD_READY);
    CHECK(pal_planar_pd_valid(&pd) && pal_pd_valid(&pd));
    CHECK(!pal_planar_pd_prepare(&pd,640,480,80)); /* physical pitch != logical */
    CHECK(pal_planar_pd_valid(&pd));
    CHECK(pal_pd_prepare(&pd,640,480,640) && !pal_planar_pd_valid(&pd));
    CHECK(pal_planar_screen_candidate(&info));
    CHECK(info.dpDEVICEsize==20 && info.dpBitsPixel==1 && info.dpPlanes==4 &&
          info.dpHorzRes==640 && info.dpVertRes==480 && info.dpNumColors==16 &&
          (info.dpRaster&PAL_RC_BITMAP64) &&
          !(info.dpRaster&PAL_RC_PALETTE) && (info.dpRaster&PAL_RC_DI_BITMAP));

    io.ports.cookie=&f; io.ports.in_port=io_in; io.ports.out_port=io_out;
    io.mem_read=mem_read; io.mem_write=mem_write;
    io.set_mode12=set_mode; io.restore=restore;
    pal_vga_planar_setup(&card,io,524288UL);
    pal_vga_planar_make_hardware(&card,&hw);
    CHECK(!pal_planar_screen_start(&screen,&hw,0,publish,&f));
    CHECK(!f.attempts && !f.calls && !f.accesses);

    wrong.context=&f; wrong.initialize=wrong_init; wrong.set_mode=wrong_mode;
    wrong.shutdown=wrong_stop; wrong.read_byte=wrong_read; wrong.write_byte=wrong_write;
    wrong.set_palette=0; wrong.install_accel=0;
    wrong.shutdown=0;
    CHECK(!pal_planar_screen_start(&screen,&wrong,TOKEN,publish,&f));
    CHECK(!f.attempts && !f.calls && !f.accesses);
    wrong.shutdown=wrong_stop;
    CHECK(!pal_planar_screen_start(&screen,&wrong,TOKEN,publish,&f));
    CHECK(!screen.running && !screen.binding.active && f.attempts==1 &&
          f.restores==1 && !f.calls && !f.bad && !memcmp(&before,&f.published,20));

    f.refuse=1;
    CHECK(!pal_planar_screen_start(&screen,&hw,TOKEN,publish,&f));
    CHECK(!screen.running && !screen.binding.active && !card.active &&
          f.attempts==2 && f.restores==2 && f.calls==1 && !f.bad &&
          bios_mode()==3 && !memcmp(&before,&f.published,20));
    CHECK(!pal_planar_screen_snapshot(&screen,TOKEN,&pd));

    f.refuse=0;
    CHECK(pal_planar_screen_start(&screen,&hw,TOKEN,publish,&f));
    CHECK(card.startup_stage==PAL_VGA_PLANAR_OK);
    CHECK(screen.running && card.active && f.calls==2 && f.attempts==3 &&
          f.restores==2 && !f.bad);
    CHECK(pal_planar_screen_snapshot(&screen,TOKEN,&snapshot));
    CHECK(!memcmp(&snapshot,&f.published,20));
    CHECK(!pal_planar_screen_start(&screen,&hw,TOKEN,publish,&f));
    CHECK(!pal_planar_screen_device(&screen,TOKEN+1));
    CHECK(!pal_planar_screen_snapshot(&screen,TOKEN+1,&pd));
    for(n=0;n<16;++n) {
        CHECK(pal_planar_screen_colorinfo(&screen,TOKEN,rgb[n],&physical,&logical));
        CHECK(physical==n && logical==rgb[n]);
        CHECK(pal_planar_screen_colorinfo(&screen,TOKEN,n,0,&logical));
        CHECK(logical==rgb[n]);
    }
    /* Complete binary ROP2 truth table against independent per-bit oracle. */
    for(rop=1;rop<=16;++rop) for(src=0;src<16;++src) for(dst=0;dst<16;++dst) {
        CHECK(pal_planar_screen_pixel(&screen,TOKEN,0,0,dst,13,&value) && value==1);
        CHECK(pal_planar_screen_pixel(&screen,TOKEN,0,0,src,rop,&value) && value==1);
        CHECK(pal_planar_screen_pixel(&screen,TOKEN,0,0,0,0,&value));
        CHECK(value==oracle(rop,src,dst));
    }
    for(n=0;n<8;++n)
        CHECK(pal_planar_screen_pixel(&screen,TOKEN,(int)n,1,n<4?7:8,13,&value));
    CHECK(pal_planar_screen_scanlr(&screen,TOKEN,0,1,8,1,&found) && found==4);
    CHECK(pal_planar_screen_scanlr(&screen,TOKEN,7,1,7,3,&found) && found==3);
    accesses=f.accesses; value=0xdecafUL;
    CHECK(!pal_planar_screen_pixel(&screen,TOKEN+1,0,0,1,13,&value));
    CHECK(!pal_planar_screen_pixel(&screen,TOKEN,0,0,16,13,&value));
    CHECK(!pal_planar_screen_pixel(&screen,TOKEN,640,0,1,13,&value));
    CHECK(value==0xdecafUL && f.accesses==accesses);
    screen.pdevice.pitch=80;
    CHECK(!pal_planar_screen_device(&screen,TOKEN));
    screen.pdevice=snapshot;
    screen.device.surface.format=RG_FMT_INDEX8;
    CHECK(!pal_planar_screen_device(&screen,TOKEN));
    screen.device.surface.format=RG_FMT_INDEX4;
    CHECK(pal_planar_screen_device(&screen,TOKEN)==&screen.device);

    session.screen=screen_lookup;session.screen_context=&screen;session.token=TOKEN;
    CHECK(pal_ddi_policy_fixed16(&session.policy,&screen.colors));
    CHECK(!test_planar_targets(&session,TOKEN));
    pal_planar_screen_stop(&screen);
    CHECK(!screen.running && !screen.binding.active && !card.active &&
          f.restores==3 && bios_mode()==3 && !f.bad);
    CHECK(!pal_planar_screen_pixel(&screen,TOKEN,0,0,0,0,&value));
    stopped.token=TOKEN; stopped.bitmap=0;
    CHECK(!pal_ddi_target_pixel(&session,0,&stopped,0,0,0,0,&value));
    CHECK(!pal_ddi_target_blit(&session,0,&stopped,0,0,0,0,0,1,1,0x550000UL,0,0));
    pal_planar_screen_stop(&screen);
    CHECK(f.restores==3);
    CHECK(!test_index8_targets());
    puts("PASS: staged planar PDEVICE/capability, publication/rollback, 16 colors, 4096 ROP2 cases, ScanLR and token guards");
    return 0;
}
