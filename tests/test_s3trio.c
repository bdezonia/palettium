/* Independent single-window test model, not an emulator or a hardware
 * timing proof. Verify register masks and physical aperture addresses. */
#include <stdio.h>
#include <string.h>
#include "s3trio.h"
#define CHECK(c) do { if(!(c)) {fprintf(stderr,"FAIL S3 line %d: %s\n",__LINE__,#c);return 1;} } while(0)
typedef struct Mock {
    rg_u8 cr[256],sr[256],gc[256];
    unsigned ci,si,gi,misc;
    unsigned data_writes,bank_writes,reads,writes,errors,attempts,restores;
    unsigned no_mode,bad_layout,no_bank;
    unsigned dac_count,dac[4];
    rg_u8 bytes[327680];
} Mock;
static Mock f;
static rg_u8 in(void *ctx,unsigned port)
{
    Mock *m=(Mock *)ctx;
    switch(port) {
    case 0x3cc: return (rg_u8)m->misc;
    case 0x3b4: case 0x3d4: return (rg_u8)m->ci;
    case 0x3b5: case 0x3d5: return m->cr[m->ci];
    case 0x3c4: return (rg_u8)m->si;
    case 0x3c5: return m->sr[m->si];
    case 0x3ce: return (rg_u8)m->gi;
    case 0x3cf: return m->gc[m->gi];
    default: ++m->errors; return 0;
    }
}
static void out(void *ctx,unsigned port,rg_u8 v)
{
    Mock *m=(Mock *)ctx;
    switch(port) {
    case 0x3b4: case 0x3d4: m->ci=v; break;
    case 0x3c4: m->si=v; break;
    case 0x3ce: m->gi=v; break;
    case 0x3b5: case 0x3d5:
        ++m->data_writes;
        if(m->ci==0x38u ||
           (m->ci==0x39u && m->cr[0x38]==0x48u) ||
           (m->cr[0x38]==0x48u && m->cr[0x39]==0xa0u)) {
            if(m->ci==0x6a) {
                ++m->bank_writes;
                if(m->no_bank) break;
            }
            m->cr[m->ci]=v;
        } else ++m->errors;
        break;
    case 0x3c8: case 0x3c9:
        if(m->dac_count<4u) m->dac[m->dac_count++]=v;
        else ++m->errors;
        break;
    default: ++m->errors; break;
    }
}
static unsigned long addr(Mock *m,unsigned off)
{
    unsigned bank=m->cr[0x6a]&63u;
    if(!bank) bank=(m->cr[0x35]&15u)|((m->cr[0x51]&12u)<<2);
    if(!(m->cr[0x31]&1u) || bank>=5u || off>=65536UL) {
        ++m->errors; return 0;
    }
    return 65536UL*bank+off;
}
static rg_u8 read_mem(void *ctx,unsigned off)
{
    Mock *m=(Mock *)ctx; ++m->reads; return m->bytes[addr(m,off)];
}
static void write_mem(void *ctx,unsigned off,rg_u8 v)
{
    Mock *m=(Mock *)ctx; ++m->writes; m->bytes[addr(m,off)]=v;
}
static void read_block(void *ctx,unsigned off,rg_u8 *b,unsigned n)
{
    Mock *m=(Mock *)ctx;
    if((unsigned long)off+n>65536UL) {++m->errors;return;}
    while(n--) *b++=read_mem(ctx,off++);
}
static void write_block(void *ctx,unsigned off,const rg_u8 *b,unsigned n)
{
    Mock *m=(Mock *)ctx;
    if((unsigned long)off+n>65536UL) {++m->errors;return;}
    while(n--) write_mem(ctx,off++,*b++);
}
static int mode(void *ctx,unsigned n)
{
    Mock *m=(Mock *)ctx;
    ++m->attempts;
    if(n!=0x69u) {++m->errors;return 0;}
    m->misc=1; m->cr[0x01]=79; m->cr[0x07]=2; m->cr[0x12]=0xdf;
    m->cr[0x13]=m->bad_layout?81:80; m->cr[0x31]=8;
    m->cr[0x35]=0x53; m->cr[0x51]=0x0c;
    m->cr[0x3a]=0x10; m->cr[0x6a]=3; m->gc[6]=5;
    return !m->no_mode;
}
static void restore(void *ctx)
{
    Mock *m=(Mock *)ctx;
    ++m->restores; m->cr[0x38]=m->cr[0x39]=0;
}
static void setup(S3TrioState *s,RG_Hardware *hw,RG_Mode *m)
{
    S3TrioPort io;
    memset(&f,0,sizeof(f)); memset(&io,0,sizeof(io));
    f.misc=1; f.ci=0x17; f.si=2; f.gi=4;
    f.cr[0x30]=0xe1; f.cr[0x2d]=0x88; f.cr[0x2e]=0x11;
    f.cr[0x2f]=1; f.cr[0x36]=0x82;
    io.cookie=&f; io.in_port=in; io.out_port=out;
    io.mem_read=read_mem; io.mem_write=write_mem;
    io.mem_read_block=read_block; io.mem_write_block=write_block;
    io.set_mode=mode; io.restore=restore;
    s3trio_setup(s,io); s3trio_make_hardware(s,hw);
    memset(m,0,sizeof(*m)); m->width=640; m->height=480; m->format=RG_FMT_INDEX8;
}
int main(void)
{
    S3TrioState s; S3TrioIdentity id;
    RG_Hardware hw; RG_Mode m; RG_Device d; RG_HwBinding b;
    rg_u8 a[100],c[100];
    unsigned i,k,prev;
    rg_pixel pixel;
    memset(&b,0,sizeof(b));
    setup(&s,&hw,&m);
    CHECK(s3trio_identify(&s.io,&id) && id.reported_bytes==2097152UL);
    CHECK(f.ci==0x17 && !f.data_writes && !f.attempts && !f.reads && !f.writes);
    f.misc=0;
    CHECK(s3trio_identify(&s.io,&id) && id.crtc==0x3b4);
    CHECK(s3trio_memory_size(0)==4194304UL && s3trio_memory_size(0xc0)==1048576UL);
    for(i=1;i<8;++i) if(i!=4 && i!=6)
        CHECK(!s3trio_memory_size((rg_u8)(i<<5)));
    puts("PASS: original Trio64 identity and capacity decode, mono/color index preservation");
    for(i=0;i<6u;++i) {
        setup(&s,&hw,&m);
        if(i==0) f.cr[0x2e]=0x10;
        if(i==1) f.cr[0x2f]=0x40;
        if(i==2) f.cr[0x36]=0xe0;
        if(i==3) m.width=800;
        if(i==4) f.cr[0x2d]=0x89;
        if(i==5) f.cr[0x30]=0xff;
        CHECK(!rg_hw_open(&b,&d,&hw,&m) && !b.active &&
              !f.data_writes && !f.attempts && !f.restores && !f.reads && !f.writes);
    }
    for(i=0;i<3u;++i) {
        setup(&s,&hw,&m);
        if(i==0) f.no_mode=1;
        if(i==1) f.bad_layout=1;
        if(i==2) f.no_bank=1;
        CHECK(!rg_hw_open(&b,&d,&hw,&m) && !b.active && !s.active &&
              f.attempts==1 && f.restores==1 && !f.reads && !f.writes);
        CHECK(s.stage==2u+i);
    }
    puts("PASS: wrong-chip/mode preflight refusal, BIOS/layout/bank rollback without aperture writes");
    setup(&s,&hw,&m);
    CHECK(rg_hw_open(&b,&d,&hw,&m) && b.active && s.stage==5 &&
          m.stride==640 && m.capacity==307200UL && f.cr[0x35]==0x50 &&
          f.cr[0x51]==0 && f.cr[0x6a]==0 && (f.cr[0x31]&1));
    CHECK(d.ops.pixel==rg_software_pixel && d.ops.fill==rg_software_fill &&
          d.ops.blit==rg_software_blit && d.read_block && d.write_block);
    CHECK(rg_hw_palette(&b,9,255,128,3));
    CHECK(f.dac_count==4 && f.dac[0]==9 && f.dac[1]==63 && f.dac[2]==32 && !f.dac[3]);
    for(i=0;i<5u;++i) {
        hw.write_byte(hw.context,65536UL*i,(rg_u8)(67+i));
        hw.write_byte(hw.context,65536UL*i+20,(rg_u8)(150+i));
    }
    for(i=0;i<5u;++i) {
        CHECK(hw.read_byte(hw.context,65536UL*i)==67+i &&
              hw.read_byte(hw.context,65536UL*i+20)==150+i);
    }
    prev=f.bank_writes;
    CHECK(hw.read_byte(hw.context,262145UL)==0 && f.bank_writes==prev);
    for(i=0;i<100u;++i) a[i]=(rg_u8)(i*5u);
    d.write_block(d.vram_context,65510UL,a,100);
    d.read_block(d.vram_context,65510UL,c,100);
    CHECK(!memcmp(a,c,100) && !memcmp(f.bytes+65510UL,a,100));
    /* Use exactly the normal shared drawing operations. */
    d.ops.fill(&d,0,102,640,3,77);
    for(i=0;i<3u;++i) for(k=0;k<640u;++k)
        CHECK(f.bytes[(102UL+i)*640UL+k]==77);
    d.ops.blit(&d,&d,12,103,0,102,80,2,RG_ROP_COPY);
    CHECK(rg_get_pixel(&d,12,104,&pixel) && pixel==77);
    CHECK(rg_put_pixel(&d,639,479,255) && f.bytes[307199UL]==255u);
    prev=f.reads+f.writes+f.bank_writes;
    hw.write_byte(hw.context,307200UL,1);
    CHECK(hw.read_byte(hw.context,307200UL)==0);
    d.write_block(d.vram_context,307190UL,a,100);
    CHECK(prev==f.reads+f.writes+f.bank_writes);
    rg_hw_close(&b);
    CHECK(!s.active && !b.active && f.restores==1 && !f.errors);
    hw.write_byte(hw.context,0,1);
    CHECK(hw.read_byte(hw.context,0)==0 && prev==f.reads+f.writes+f.bank_writes);
    CHECK(rg_hw_open(&b,&d,&hw,&m)); rg_hw_close(&b);
    CHECK(f.restores==2 && !f.errors);
    puts("PASS: native bank selection, 64K-crossing blocks, shared raster, palette, bounds and reopen");
    return 0;
}
