/* RG_Hardware integration over independent DOS VGA register/plane mock.
 * Each invocation starts a fresh simulated machine. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dos.h"
#include "conio.h"
#include "vga_planar_hw.h"
#include "rg_cursor.h"

#define CHECK(c) do { if(!(c)) {fprintf(stderr,"FAIL %d %s\n",__LINE__,#c); return 1;} } while(0)
extern void mock_planar_direction(unsigned);
unsigned char mock_planar_read(unsigned);
void mock_planar_write(unsigned,unsigned char);
typedef struct Fixture {
    unsigned attempts,restores,reads,writes,port_reads,port_writes;
    PAL_VgaPlanarHardware *card;
    int fail_gc,restore_active;
} Fixture;

static unsigned bios_mode(void)
{
    union REGS r;
    memset(&r,0,sizeof r); r.h.ah=0x0f; int86(0x10,&r,&r);
    return r.h.al;
}
static void bios_set(unsigned mode)
{
    union REGS r;
    memset(&r,0,sizeof r); r.h.al=(unsigned char)mode; int86(0x10,&r,&r);
}
static int set_mode(void *ctx)
{
    Fixture *f=(Fixture *)ctx;
    ++f->attempts; bios_set(0x12);
    return bios_mode()==0x12;
}
static void restore(void *ctx)
{
    Fixture *f=(Fixture *)ctx;
    if(f->card->active || f->card->attempted) f->restore_active=1;
    ++f->restores; bios_set(3);
}
static rg_u8 io_in(void *ctx,unsigned port)
{
    Fixture *f=(Fixture *)ctx;
    ++f->port_reads;
    return (rg_u8)inp(port);
}
static void io_out(void *ctx,unsigned port,rg_u8 value)
{
    Fixture *f=(Fixture *)ctx;
    ++f->port_writes;
    if(f->fail_gc && port==0x3cf && inp(0x3ce)==8) return;
    outp(port,value);
}
static rg_u8 mem_read(void *ctx,unsigned addr)
{
    Fixture *f=(Fixture *)ctx;
    ++f->reads;
    return mock_planar_read(addr);
}
static void mem_write(void *ctx,unsigned addr,rg_u8 val)
{
    Fixture *f=(Fixture *)ctx;
    ++f->writes;
    mock_planar_write(addr,val);
}
int main(int argc,char **argv)
{
    PAL_VgaPlanarHardware card;
    PAL_VgaPlanarPort io;
    Fixture f;
    RG_Hardware hw;
    RG_HwBinding b,other;
    RG_Device dev,second;
    RG_Mode m,request;
    unsigned x,y,p,expected,ports,mem,opens,stops;
    rg_pixel px;
    int failure;
    CHECK(argc==2);
    memset(&f,0,sizeof f); memset(&b,0,sizeof b); memset(&other,0,sizeof other);
    f.card=&card;
    io.ports.cookie=&f; io.ports.in_port=io_in; io.ports.out_port=io_out;
    io.mem_read=mem_read; io.mem_write=mem_write; io.set_mode12=set_mode;
    io.restore=restore;
    request.width=640; request.height=480; request.format=RG_FMT_INDEX4;
    request.stride=0; request.capacity=0;
    /* Preflight failures before mode attempt must do no I/O or restore. */
    pal_vga_planar_setup(&card,io,0);
    pal_vga_planar_make_hardware(&card,&hw);
    m=request; CHECK(!rg_hw_open(&b,&dev,&hw,&m));
    CHECK(!f.attempts && !f.restores && !f.port_reads && !f.port_writes);
    pal_vga_planar_setup(&card,io,524288UL);
    m=request; m.format=RG_FMT_INDEX8;
    CHECK(!rg_hw_open(&b,&dev,&hw,&m));
    m=request; m.width=800;
    CHECK(!rg_hw_open(&b,&dev,&hw,&m));
    CHECK(!f.attempts && !f.restores && !f.port_reads && !f.port_writes);
    io.restore=0;
    pal_vga_planar_setup(&card,io,524288UL);
    m=request; CHECK(!rg_hw_open(&b,&dev,&hw,&m));
    CHECK(!f.attempts && !f.restores && !f.port_reads && !f.port_writes);
    io.restore=restore;
    pal_vga_planar_setup(&card,io,524288UL);
    failure=strcmp(argv[1],"ok")!=0;
    f.fail_gc=strcmp(argv[1],"gc")==0;
    m=request;
    if(failure) {
        CHECK(!rg_hw_open(&b,&dev,&hw,&m));
        CHECK(!b.active && !card.active && !card.attempted);
        CHECK(f.attempts==1 && f.restores==1 && !f.restore_active);
        CHECK(!f.reads && !f.writes && bios_mode()==3);
        CHECK(m.stride==0 && m.capacity==0);
        ports=f.port_reads+f.port_writes;
        CHECK(hw.read_byte(hw.context,0)==0);
        hw.write_byte(hw.context,0,255);
        rg_hw_close(&b); hw.shutdown(hw.context);
        CHECK(f.restores==1 && f.port_reads+f.port_writes==ports);
        puts("PASS: VGA planar hardware rollback before framebuffer access");
        return 0;
    }

    CHECK(rg_hw_open(&b,&dev,&hw,&m));
    CHECK(b.active && card.active && card.attempted && f.attempts==1 &&
          f.restores==0 && bios_mode()==0x12);
    CHECK(m.stride==320UL && m.capacity==153600UL &&
          dev.surface.format==RG_FMT_INDEX4 && dev.surface.pixel_ops);
    CHECK(!hw.set_palette && hw.install_accel && dev.read_block && dev.write_block &&
          dev.ops.fill!=rg_software_fill &&
          !rg_hw_palette(&b,0,255,255,255));
    ports=f.port_reads+f.port_writes;
    CHECK(!rg_hw_open(&b,&dev,&hw,&m));
    CHECK(!rg_hw_open(&other,&second,&hw,&m));
    CHECK(f.attempts==1 && f.port_reads+f.port_writes==ports);
    /* Draw two full 16-pixel rows plus last cell via shared renderer.
     * Independently check raw VGA plane bits from mock aperture. */
    for(y=0;y<2;++y) for(x=0;x<16;++x)
        CHECK(rg_put_pixel(&dev,(int)x,(int)y,(x+3*y)&15u));
    CHECK(rg_put_pixel(&dev,639,479,11));
    for(y=0;y<2;++y) for(x=0;x<16;++x) {
        CHECK(rg_get_pixel(&dev,(int)x,(int)y,&px));
        CHECK(px==((x+3*y)&15u));
    }
    CHECK(rg_get_pixel(&dev,639,479,&px) && px==11);
    mock_planar_direction(1);
    for(p=0;p<4;++p) {
        outp(0x3ce,4); outp(0x3cf,p);
        for(y=0;y<2;++y) {
            unsigned byte,k;
            for(byte=0;byte<2;++byte) {
                expected=0;
                for(k=0;k<8;++k)
                    if(((byte*8u+k+3u*y)&15u)&(1u<<p)) expected|=128u>>k;
                CHECK(*(rg_u8 *)mock_dos_fp(0xa000,y*80u+byte)==expected);
            }
        }
        CHECK(*(rg_u8 *)mock_dos_fp(0xa000,38399u)==((11u&(1u<<p))?1u:0u));
    }
    /* Fully aligned block writes/readbacks use four plane selects and
     * no destination reads. Verify bytes against independent pixels. */
    {
        rg_u8 in[128],out[128];
        unsigned k,reads,writes;
        for(k=0;k<128u;++k) in[k]=(rg_u8)(k*37u+13u);
        ports=f.port_writes; reads=f.reads; writes=f.writes;
        dev.write_block(dev.vram_context,320UL*4UL,in,128);
        CHECK(f.port_writes-ports==8u && f.reads==reads && f.writes-writes==128u);
        ports=f.port_writes; reads=f.reads;
        dev.read_block(dev.vram_context,320UL*4UL,out,128);
        CHECK(f.port_writes-ports==8u && f.reads-reads==128u && !memcmp(in,out,128));
        for(k=0;k<256u;++k) {
            CHECK(rg_get_pixel(&dev,(int)k,4,&px));
            CHECK(px==((in[k/2u]>>((k&1u)?0:4))&15u));
        }
        /* Unaligned head/tail preserve the other logical bytes. */
        dev.write_block(dev.vram_context,1281UL,in,125u);
        dev.read_block(dev.vram_context,1280UL,out,128u);
        CHECK(out[0]==in[0] && out[126]==in[126] && out[127]==in[127] &&
              !memcmp(out+1,in,125u));
        ports=f.port_writes; reads=f.reads; writes=f.writes;
        dev.write_block(dev.vram_context,153599UL,in,2);
        dev.read_block(dev.vram_context,153599UL,out,2);
        CHECK(f.port_writes==ports && f.reads==reads && f.writes==writes);
        /* All-plane aligned fill: one aperture write per eight pixels. */
        ports=f.port_writes; reads=f.reads; writes=f.writes;
        dev.ops.fill(&dev,0,10,640,40,6);
        CHECK(f.port_writes-ports==10u && f.reads==reads && f.writes-writes==3200u);
        for(y=9;y<51;++y) for(x=0;x<640;x+=7) {
            CHECK(rg_get_pixel(&dev,(int)x,(int)y,&px));
            CHECK(px==(y>=10u && y<50u?6u:0u));
        }
        /* Pixel writes avoid generic packed read/modify/write. */
        ports=f.port_writes; reads=f.reads; writes=f.writes;
        CHECK(rg_put_pixel(&dev,3,10,13));
        CHECK(f.port_writes-ports==10u && f.reads-reads==1u && f.writes-writes==1u);
        CHECK(rg_get_pixel(&dev,3,10,&px) && px==13u);
        CHECK(rg_get_pixel(&dev,2,10,&px) && px==6u);
        CHECK(rg_get_pixel(&dev,4,10,&px) && px==6u);
        /* Every possible logical packed mask (including masks of
         * individual color bits), preserving the untouched neighbor. */
        for(k=0;k<256u;++k) {
            unsigned v=(k*17u+3u)&255u;
            rg_write_byte(&dev,3200UL,0x6bu);
            rg_write_masked_byte(&dev,3200UL,(rg_u8)v,(rg_u8)k);
            CHECK(rg_read_byte(&dev,3200UL)==((0x6bu&~k)|(v&k)));
            CHECK(inp(0x3ce)==4);
            outp(0x3ce,5); CHECK(inp(0x3cf)==0u);
            outp(0x3ce,8); CHECK(inp(0x3cf)==255u);
        }
        rg_write_byte(&dev,3200UL,0x66u);
        /* Clip and preserve both partial-byte neighbors. */
        dev.ops.fill(&dev,3,10,14,2,9);
        for(y=10;y<12;++y) for(x=0;x<24;++x) {
            CHECK(rg_get_pixel(&dev,(int)x,(int)y,&px));
            CHECK(px==(x>=3u && x<17u?9u:6u));
        }
        dev.ops.fill(&dev,-7,479,10,20,12);
        CHECK(rg_get_pixel(&dev,2,479,&px) && px==12u);
        CHECK(rg_get_pixel(&dev,3,479,&px) && px==0u);
        CHECK(rg_get_pixel(&dev,639,479,&px) && px==11u);
        puts("PASS: planar block conversion, mode-2 masked pixel and all-plane fill, bounded I/O traffic");
    }
    /* Real backend + shared cursor row path. An aligned 32x32 solid
     * cursor needs only four plane selections per saved row; raw
     * plane bytes round-trip exactly after the grouped restore. */
    {
        static RG_Cursor cursor;
        rg_u8 a[128],bmask[128];
        unsigned rd,wr,port_count;
        memset(a,0,sizeof(a)); memset(bmask,0xff,sizeof(bmask));
        dev.ops.fill(&dev,0,100,32,32,6u);
        rg_cursor_init(&cursor);
        CHECK(rg_cursor_shape(&cursor,a,bmask,32,32,0,0));
        rd=f.reads; wr=f.writes; port_count=f.port_writes;
        CHECK(rg_cursor_show(&cursor,&dev,0,100));
        CHECK(f.reads-rd==512u && f.writes-wr==256u &&
              f.port_writes-port_count==384u);
        CHECK(rg_get_pixel(&dev,7,111,&px) && px==15u);
        rd=f.reads; wr=f.writes; port_count=f.port_writes;
        rg_cursor_hide(&cursor);
        CHECK(f.reads==rd && f.writes-wr==256u &&
              f.port_writes-port_count==128u);
        for(y=100;y<132;++y) for(x=0;x<32;++x)
            CHECK(rg_get_pixel(&dev,(int)x,(int)y,&px) && px==6u);
        /* Sparse, unaligned, clipped shape with all four AND/XOR
         * states; preserve writes to transparent pixels during show. */
        memset(a,0xff,sizeof(a)); memset(bmask,0,sizeof(bmask));
        a[0]=0x5fu; bmask[0]=0x30u;
        a[4]=0x5fu; bmask[4]=0x30u;
        dev.ops.fill(&dev,0,150,16,2,6u);
        CHECK(rg_cursor_shape(&cursor,a,bmask,32,2,0,0));
        CHECK(rg_cursor_show(&cursor,&dev,-1,150));
        CHECK(rg_get_pixel(&dev,0,150,&px) && px==6u);
        CHECK(rg_get_pixel(&dev,1,150,&px) && px==15u);
        CHECK(rg_get_pixel(&dev,2,150,&px) && px==9u);
        CHECK(cursor.saved[2]==6u && cursor.saved[3]==6u);
        CHECK(rg_put_pixel(&dev,0,150,12u));
        rg_cursor_hide(&cursor);
        CHECK(rg_get_pixel(&dev,0,150,&px) && px==12u);
        CHECK(rg_get_pixel(&dev,1,150,&px) && px==6u);
        CHECK(rg_get_pixel(&dev,2,150,&px) && px==6u);
        puts("PASS: actual VGA cursor block save/draw/restore, bounded aperture traffic");
    }
    ports=f.port_reads+f.port_writes; mem=f.reads+f.writes;
    CHECK(hw.read_byte(hw.context,153600UL)==0);
    hw.write_byte(hw.context,153600UL,255);
    CHECK(f.port_reads+f.port_writes==ports && f.reads+f.writes==mem);
    rg_hw_close(&b);
    CHECK(!card.active && !b.active && !dev.surface.capacity &&
          f.restores==1 && !f.restore_active && bios_mode()==3);
    CHECK(hw.read_byte(hw.context,0)==0);
    hw.write_byte(hw.context,0,255);
    rg_hw_close(&b); hw.shutdown(hw.context);
    CHECK(f.port_reads+f.port_writes==ports && f.reads+f.writes==mem &&
          f.restores==1);
    /* Reopening an inactive backend is permitted. */
    opens=f.attempts; stops=f.restores;
    m=request; CHECK(rg_hw_open(&b,&dev,&hw,&m));
    CHECK(f.attempts==opens+1 && card.active);
    rg_hw_close(&b);
    CHECK(f.restores==stops+1 && !card.active && bios_mode()==3);
    puts("PASS: VGA planar RG_Hardware open/draw/close/reopen, fixed palette, bounds, raw plane oracle");
    return 0;
}
