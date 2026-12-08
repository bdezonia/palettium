/* Independent single-window test model, not an emulator or a hardware
 * timing proof. Verify register masks and physical aperture addresses. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "s3trio.h"
#include "pal_s3_session.h"
#include "pal_screen_backing.h"
#include "rg_gdi_blit.h"
#define CHECK(c) do { if(!(c)) {fprintf(stderr,"FAIL S3 line %d: %s\n",__LINE__,#c);return 1;} } while(0)
typedef struct Mock {
    rg_u8 cr[256],sr[256],gc[256];
    unsigned ci,si,gi,misc;
    unsigned data_writes,bank_writes,reads,writes,errors,attempts,restores;
    unsigned no_mode,bad_layout,no_bank,alias_legacy,resumes;
    unsigned dac_count,dac[4];
    rg_u8 dac_palette[256][3];
    unsigned adv,word_writes,word_reads,commands,busy_reads,stall,stall_after;
    unsigned reset_writes,engine_err,fifo_run;
    unsigned fault_notices,fault_stage,fault_status,fault_submitted,wrong_engine;
    unsigned curx,cury,dstx,dsty,major,minor,mix,fg,wmask,rmask,multi[16];
    rg_u8 bytes[327680];
} Mock;
static Mock f;
static PAL_ScreenBacking test_shadow;
static S3TrioState *pause_card;
static unsigned pause_port;
static int shadow_alloc(PAL_BackingBlock *b,unsigned n)
{
    b->bytes=malloc(n);
    return b->bytes!=0;
}
static void shadow_free(PAL_BackingBlock *b) { free(b->bytes); }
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
    case 0x3c8: m->dac_count=0; /* new palette entry */
        /* fall through */
    case 0x3c9:
        if(m->dac_count<4u) {
            m->dac[m->dac_count++]=v;
            if(m->dac_count==4u) {
                m->dac_palette[m->dac[0]][0]=(rg_u8)m->dac[1];
                m->dac_palette[m->dac[0]][1]=(rg_u8)m->dac[2];
                m->dac_palette[m->dac[0]][2]=(rg_u8)m->dac[3];
            }
        }
        else ++m->errors;
        break;
    default: ++m->errors; break;
    }
}
static unsigned long addr(Mock *m,unsigned off)
{
    unsigned bank=m->cr[0x6a]&63u;
    if(!bank && !m->alias_legacy) bank=(m->cr[0x35]&15u)|((m->cr[0x51]&12u)<<2);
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
/* Independently model actual documented mix codes rather than
 * copying the driver's ROP-to-mix conversion table. */
static rg_u8 mixed(unsigned code,rg_u8 a,rg_u8 b)
{
    unsigned v;
    switch(code) {
    case 0: v=~b; break; case 1: v=0; break; case 2: v=255; break;
    case 3: v=b; break; case 4: v=~a; break; case 5: v=a^b; break;
    case 6: v=~(a^b); break; case 7: v=a; break; case 8: v=~(a&b); break;
    case 9: v=~a|b; break; case 10: v=a|~b; break; case 11: v=a|b; break;
    case 12: v=a&b; break; case 13: v=a&~b; break; case 14: v=~a&b; break;
    default: v=~(a|b); break;
    }
    return (rg_u8)v;
}
static void execute(Mock *m,unsigned cmd)
{
    unsigned x,y,dx,dy,sx,sy,op=cmd&0xe000u;
    int xs=(cmd&0x20u)?1:-1,ys=(cmd&0x80u)?1:-1;
    rg_u8 a,b;
    if((m->cr[0x50]&0xf1u)!=0x40u || m->adv!=5u ||
       (cmd&~0xe0a0u)!=0x11u || (op!=0x4000u && op!=0xc000u) ||
       m->wmask!=255u || m->rmask!=255u ||
       m->multi[1]!=0u || m->multi[2]!=0u ||
       m->multi[3]!=479u || m->multi[4]!=639u ||
       m->multi[10] || m->multi[14] ||
       (m->mix&0x60u)!=(op==0x4000u?0x20u:0x60u)) {
        ++m->engine_err; return;
    }
    for(y=0;y<=m->minor;++y) for(x=0;x<=m->major;++x) {
        sx=(unsigned)((int)m->curx+xs*(int)x);
        sy=(unsigned)((int)m->cury+ys*(int)y);
        dx=op==0x4000u?sx:(unsigned)((int)m->dstx+xs*(int)x);
        dy=op==0x4000u?sy:(unsigned)((int)m->dsty+ys*(int)y);
        if(sx>=640u || sy>=480u || dx>=640u || dy>=480u) {
            ++m->engine_err; return;
        }
        a=op==0x4000u?(rg_u8)m->fg:m->bytes[sy*640UL+sx];
        b=m->bytes[dy*640UL+dx];
        m->bytes[dy*640UL+dx]=mixed(m->mix&15u,a,b);
    }
    ++m->commands;
    if(m->wrong_engine) m->bytes[65535UL]^=1u;
    m->busy_reads=3u;
    if(m->stall_after) m->stall=1;
}
static unsigned in_word(void *ctx,unsigned p)
{
    Mock *m=(Mock *)ctx;
    ++m->word_reads;
    if(!(m->cr[0x40]&1u)) {++m->engine_err;return 65535u;}
    if(p==0x4ae8u) return m->adv;
    if(p!=0x9ae8u) {++m->engine_err;return 65535u;}
    if(m->stall) return 0x0200u;
    if(m->busy_reads) {--m->busy_reads;return 0x0201u;}
    m->fifo_run=0;
    return 0x0400u;
}
static void out_word(void *ctx,unsigned p,unsigned v)
{
    Mock *m=(Mock *)ctx;
    ++m->word_writes;
    if(!(m->cr[0x40]&1u)) {++m->engine_err;return;}
    if(p==0x42e8u) {
        if(v!=0x8000u && v!=0x4000u) ++m->engine_err;
        ++m->reset_writes; m->stall=0; m->busy_reads=0; return;
    }
    if(m->stall || m->busy_reads) {++m->engine_err;return;}
    if(p!=0x4ae8u && ++m->fifo_run>8u) ++m->engine_err;
    switch(p) {
    case 0x4ae8: m->adv=v;break;
    case 0x82e8: m->cury=v;break;
    case 0x86e8: m->curx=v;break;
    case 0x8ae8: m->dsty=v;break;
    case 0x8ee8: m->dstx=v;break;
    case 0x96e8: m->major=v;break;
    case 0xa6e8: m->fg=v;break;
    case 0xaae8: m->wmask=v;break;
    case 0xaee8: m->rmask=v;break;
    case 0xbae8: m->mix=v;break;
    case 0xbee8: m->multi[(v>>12)&15u]=v&4095u;
        if(!(v&0xf000u)) m->minor=v&4095u;
        break;
    case 0x9ae8: execute(m,v);break;
    default: ++m->engine_err;break;
    }
    if (pause_card && p==pause_port) {
        pal_screen_backing_suspend(&test_shadow);
        s3trio_pause_engine(pause_card);
        pause_card=0;
    }
}
static void fault_notice(void *ctx,unsigned stage,unsigned status,unsigned submitted)
{
    Mock *m=(Mock *)ctx;
    ++m->fault_notices;
    m->fault_stage=stage; m->fault_status=status; m->fault_submitted=submitted;
}
static int mode(void *ctx,unsigned n)
{
    Mock *m=(Mock *)ctx;
    ++m->attempts;
    if(n!=0x69u) {++m->errors;return 0;}
    m->adv=5; m->cr[0x40]=0; m->cr[0x50]=0x40;
    m->misc=1; m->cr[0x01]=79; m->cr[0x07]=2; m->cr[0x12]=0xdf;
    m->cr[0x13]=m->bad_layout?81:80; m->cr[0x31]=8;
    m->cr[0x35]=0x53; m->cr[0x51]=0x0c;
    m->cr[0x3a]=0x10; m->cr[0x6a]=3; m->gc[6]=5;
    return !m->no_mode;
}
static int resume(void *ctx,unsigned n)
{
    Mock *m=(Mock *)ctx;
    ++m->resumes;
    m->busy_reads=0; m->fifo_run=0;
    return mode(ctx,n);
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
    io.set_mode=mode; io.resume_mode=resume; io.restore=restore;
    io.in_word=in_word; io.out_word=out_word; io.engine_fault=fault_notice;
    s3trio_setup(s,io); s3trio_make_hardware(s,hw);
    memset(m,0,sizeof(*m)); m->width=640; m->height=480; m->format=RG_FMT_INDEX8;
}
/* Verify actual session transaction using a model VDD, including
 * refusal and ownership lifetime. No call is a Win16 native call. */
static unsigned vdd_step,vdd_fail,vdd_errors,vdd_shadow;
static PAL_S3Session *test_owner;
static int vdd_begin(PAL_S3Session *s)
{
    if (vdd_step || f.attempts || s->host.running) ++vdd_errors;
    vdd_step=1; test_owner=s;
    return vdd_fail!=1;
}
static int vdd_register(PAL_S3Session *s)
{
    if (vdd_step!=1 || f.attempts!=1 || !s->host.running ||
        !s->card.active || f.reads || f.writes) ++vdd_errors;
    vdd_step=2;
    return vdd_fail!=2;
}
static int vdd_capture(void)
{
    if (vdd_step!=2 || !f.reads || !f.writes) ++vdd_errors;
    vdd_step=3;
    if (vdd_fail==3) return 0;
    if (vdd_shadow) {
        if (!pal_screen_backing_prepare(&test_shadow,&test_owner->host.device,shadow_alloc,shadow_free) ||
            !pal_screen_backing_activate(&test_shadow,test_shadow.epoch)) return 0;
        test_owner->card.engine.mirror=pal_screen_backing_mirror(&test_shadow);
    }
    return 1;
}
static void vdd_end(void)
{
    if (vdd_step<1 || vdd_step>3) ++vdd_errors;
    vdd_step=4;
    if (vdd_shadow) {
        test_owner->card.engine.mirror=0;
        pal_screen_backing_release(&test_shadow);
    }
}
static int vdd_capture_engine(void)
{
    if (!test_owner->card.engine.enabled || !vdd_shadow || vdd_step!=3) return 0;
    return s3trio_engine_capture_mode(&test_owner->card) &&
           f.cr[0x40]&1u && f.cr[0x35]==0x50u;
}
static const PAL_S3VddOps vdd_ops={vdd_begin,vdd_register,vdd_capture,vdd_end,vdd_capture_engine};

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
    {
        static rg_u8 before[307200],want[307200];
        unsigned dir,rop,x,y,ix,iy,dx,dy,sx,sy,cnt;
        unsigned long at,st;
        setup(&s,&hw,&m);
        CHECK(rg_hw_open(&b,&d,&hw,&m));
        CHECK(s3trio_enable_engine(&s,&d) && s.engine.stage==4 &&
              d.ops.fill!=rg_software_fill && d.ops.blit!=rg_software_blit);
        CHECK(!s3trio_enable_engine(&s,&d));
        for(at=0;at<307200UL;++at) before[at]=(rg_u8)(at*13UL+at/641UL);
        memcpy(f.bytes,before,sizeof(before)); memcpy(want,before,sizeof(want));
        d.ops.fill(&d,3,102,31,9,0x97);
        for(y=102;y<111u;++y) for(x=3;x<34u;++x) want[640UL*y+x]=0x97;
        CHECK(!memcmp(want,f.bytes,sizeof(want)) && s.engine.fills==1UL &&
              !f.reads && !f.writes && f.commands==1u);
        for(rop=0;rop<16u;++rop) for(dir=0;dir<6u;++dir) {
            memcpy(f.bytes,before,sizeof(before)); memcpy(want,before,sizeof(want));
            sx=10;sy=100;
            dx=(dir&1u)?15u:5u;
            dy=dir<4u?((dir&2u)?103u:97u):100u;
            cnt=f.commands;
            d.ops.blit(&d,&d,(int)dx,(int)dy,(int)sx,(int)sy,30,12,rop);
            for(y=0;y<12u;++y) for(x=0;x<30u;++x) {
                at=(dy+y)*640UL+dx+x; st=(sy+y)*640UL+sx+x;
                ix=before[st]; iy=before[at];
                /* Independent truth-bit oracle. */
                want[at]=0;
                for(k=0;k<8u;++k)
                    if(rop&(1u<<((((ix>>k)&1u)<<1)|((iy>>k)&1u))))
                        want[at]|=(rg_u8)(1u<<k);
            }
            CHECK(!memcmp(want,f.bytes,sizeof(want)) &&
                  f.commands==cnt+(rop!=10u) && !f.engine_err);
        }
        CHECK(s.engine.blits==90UL && !f.reads && !f.writes && !s.engine.fault);
        cnt=f.commands;
        d.ops.fill(&d,-2,479,4,2,0x88);
        CHECK(f.bytes[306560UL]==0x88u && f.bytes[306561UL]==0x88u &&
              f.commands==cnt && s.engine.fallbacks==1UL);
        rg_hw_close(&b);
        CHECK(f.restores==1 && !f.engine_err);
        puts("PASS: S3 synchronous hardware fill and all 16 BitBlt ROPs, 96 overlap cases, fallback, no aperture traffic");

        /* Stalled FIFO before a command, and busy after a submitted
         * command. Never replay a potentially destructive operation. */
        for(dir=0;dir<2u;++dir) {
            setup(&s,&hw,&m);
            CHECK(rg_hw_open(&b,&d,&hw,&m) && s3trio_enable_engine(&s,&d));
            if(dir) f.stall_after=1; else f.stall=1;
            d.ops.blit(&d,&d,10,10,5,5,20,20,RG_ROP_XOR);
            CHECK(s.engine.fault && !s.engine.blits && f.commands==dir &&
                  s.engine.submitted==dir && !s.engine.fallbacks &&
                  f.fault_notices==1u && f.fault_stage==4u &&
                  f.fault_status==0x0200u && f.fault_submitted==dir);
            prev=f.reads+f.writes;
            hw.write_byte(hw.context,0,1);
            CHECK(hw.read_byte(hw.context,0)==0 && prev==f.reads+f.writes);
            memset(c,0xff,sizeof(c)); d.read_block(d.vram_context,0,c,sizeof(c));
            for(k=0;k<sizeof(c);++k) CHECK(!c[k]);
            CHECK(prev==f.reads+f.writes);
            d.ops.fill(&d,0,0,1,1,1);
            CHECK(f.commands==dir && f.fault_notices==1u);
            rg_hw_close(&b);
            CHECK(f.restores==1 && f.reset_writes==2u*dir && !f.engine_err);
        }
        puts("PASS: bounded pre/post command timeout, no unsafe software replay, reset and restore");
    }
    {
        static PAL_S3Session session;
        PAL_GDIINFO info,untouched;
        PAL_PDEVICE image;
        PAL_U32 token=0x12340020UL,result;
        unsigned trial;
        PAL_S3Profile profile={0x21UL,4096,PAL_S3_TRIAL_KEY,0,0,"",""};
        memset(&info,0x5a,sizeof(info)); untouched=info;
        CHECK(!pal_s3_candidate(&info,&profile));
        CHECK(!memcmp(&info,&untouched,sizeof(info)));
        profile.flags=0x11; profile.kib=2048;
        CHECK(!pal_s3_candidate(&info,&profile));
        profile.kib=4096; profile.key=4401;
        CHECK(!pal_s3_candidate(&info,&profile));
        profile.key=PAL_S3_TRIAL_KEY;
        CHECK(pal_s3_candidate(&info,&profile));
        CHECK(info.dpHorzRes==640 && info.dpVertRes==480 &&
              info.dpBitsPixel==8 && info.dpPlanes==1 &&
              info.dpDEVICEsize==sizeof(PAL_PDEVICE));
        for(trial=0;trial<6u;++trial) {
            setup(&s,&hw,&m); f.cr[0x36]=0x1e;
            if(trial==3u) f.cr[0x2e]=0x10;
            if(trial==4u) f.cr[0x36]=0x82;
            if(trial==5u) f.bad_layout=1;
            profile.flags=trial==0u?0x21UL:0x11UL;
            profile.kib=trial==1u?2048u:4096u;
            profile.key=trial==2u?4401u:PAL_S3_TRIAL_KEY;
            CHECK(!pal_s3_session_start(&session,s.io,&profile,0,token));
            CHECK(!session.host.running && !session.host.binding.active &&
                  !f.reads && !f.writes && !f.word_writes);
            CHECK(f.attempts==(trial==5u) && f.restores==(trial==5u));
        }
        setup(&s,&hw,&m); f.cr[0x36]=0x1e;
        CHECK(pal_s3_session_start(&session,s.io,&profile,0,token));
        CHECK(session.host.running && session.card.stage==5 &&
              !session.card.engine.enabled && !f.word_writes &&
              session.host.device.ops.blit==rg_software_blit);
        CHECK(pal_screen_host_gdi_snapshot(&session.host,token,&image));
        CHECK(image.width==640 && image.height==480 && image.bpp==8 && image.pitch==640);
        CHECK(!pal_screen_host_gdi_snapshot(&session.host,token+1,&image));
        CHECK(!pal_s3_session_start(&session,s.io,&profile,0,token));
        CHECK(pal_screen_host_pixel(&session.host,token,0,103,0x9a,13,&result));
        CHECK(f.bytes[65920UL]==0x9a);
        CHECK(pal_screen_host_palette(&session.host,30,255,128,0));
        CHECK(f.dac_count==4 && f.dac[0]==30 && !f.errors);
        pal_s3_session_stop(&session);
        CHECK(!session.host.running && !session.host.binding.active && f.restores==1);
        puts("PASS: S3 Standard capability, exact profile and identity gates, shared PDEVICE/palette/pixel, rollback");
    }
    {
        static PAL_S3Session session;
        PAL_GDIINFO info,untouched;
        PAL_S3Profile profile={0x0421UL,4096,PAL_S3_TRIAL_KEY,0,
                               PAL_S3_ENH_KEY,"vdds3764.386","s3911grb.3gr"};
        PAL_U32 token=0x12340020UL;
        unsigned trial;
        CHECK(pal_s3_profile_route(&profile)==PAL_S3_ENH_STARTUP);
        CHECK(pal_s3_candidate(&info,&profile));
        CHECK(info.dpBitsPixel==8 && info.dpHorzRes==640 && info.dpVertRes==480);
        strcpy(profile.grabber,"S3VGA.3GR");
        CHECK(pal_s3_profile_route(&profile)==PAL_S3_BLOCKED);
        strcpy(profile.grabber,"S3911GRB.3GR");
        untouched=info;
        for(trial=0;trial<9u;++trial) {
            PAL_S3Profile bad=profile;
            setup(&s,&hw,&m); f.cr[0x36]=0x1e;
            if(trial==0u) bad.enh_key=0;
            if(trial==1u) strcpy(bad.vdd,"*vddvga");
            if(trial==2u) strcpy(bad.vdd,"VDDTLI4.386");
            if(trial==3u) strcpy(bad.grabber,"V7VGA.3GR");
            if(trial==4u) bad.accel=2;
            if(trial==5u) bad.flags=0x31;
            if(trial==6u) strcpy(bad.vdd,"VDDS3764.386.bak");
            if(trial==7u) bad.grabber[0]=0;
            if(trial!=8u) {
                CHECK(!pal_s3_candidate(&info,&bad));
                CHECK(!memcmp(&info,&untouched,sizeof(info)));
            }
            CHECK(!pal_s3_session_start(&session,s.io,&bad,trial==8u?0:&vdd_ops,token));
            CHECK(!f.attempts && !f.restores && !f.reads && !f.writes && !f.word_writes);
            CHECK(!session.host.running && !session.host.binding.active);
        }
        setup(&s,&hw,&m); f.cr[0x36]=0x1e;
        for(trial=0;trial<5u;++trial) f.bytes[65536UL*trial+16u]=(rg_u8)(0x70u+trial);
        CHECK(pal_s3_session_start(&session,s.io,&profile,&vdd_ops,token));
        CHECK(vdd_step==3 && !vdd_errors && session.vdd==&vdd_ops);
        CHECK(session.host.running && !session.card.engine.enabled && !f.word_writes &&
              session.card.bank_scheme==S3TRIO_BANK_LEGACY &&
              f.bank_writes==1u && f.cr[0x6a]==0u && f.cr[0x35]==0x50u);
        for(trial=0;trial<5u;++trial) CHECK(f.bytes[65536UL*trial+16u]==0x70u+trial);
        for(trial=0;trial<5u;++trial) {
            session.hardware.write_byte(session.hardware.context,65536UL*trial+16u,(rg_u8)(0x90u+trial));
            CHECK(f.cr[0x35]==(0x50u|trial) && f.cr[0x51]==0u);
        }
        for(trial=0;trial<5u;++trial)
            CHECK(f.bytes[65536UL*trial+16u]==0x90u+trial);
        session.host.device.write_block(session.host.device.vram_context,65510UL,a,100);
        session.host.device.read_block(session.host.device.vram_context,65510UL,c,100);
        CHECK(!memcmp(a,c,100) && f.bank_writes==1u && !f.errors);
        /* Reentry restores the actual palette without touching VRAM, and
         * invalidates the cache despite a successful reinitialization. */
        prev=f.reads+f.writes;
        CHECK(pal_screen_host_palette(&session.host,30,1,2,3));
        session.host.defer_palette=1;
        CHECK(pal_screen_host_palette(&session.host,30,255,128,64));
        CHECK(f.dac_palette[30][0]==0u && f.dac_palette[30][1]==0u &&
              f.dac_palette[30][2]==0u);
        memset(f.dac_palette,0x7f,sizeof(f.dac_palette));
        CHECK(pal_s3_session_resume(&session));
        CHECK(f.dac_palette[30][0]==63u && f.dac_palette[30][1]==32u &&
              f.dac_palette[30][2]==16u);
        for(trial=0;trial<256u;++trial) {
            RG_Color col;
            CHECK(rg_palette_get_entry(&session.host.palette,trial,&col));
            CHECK(f.dac_palette[trial][0]==(col.red>>2) &&
                  f.dac_palette[trial][1]==(col.green>>2) &&
                  f.dac_palette[trial][2]==(col.blue>>2));
        }
        CHECK(f.resumes==1 && f.reads+f.writes==prev && !session.card.bank_valid);
        CHECK(pal_screen_host_palette(&session.host,30,128,64,255));
        CHECK(f.dac_palette[30][0]==63u);
        CHECK(pal_s3_session_replay_palette(&session));
        CHECK(f.dac_palette[30][0]==32u && f.dac_palette[30][1]==16u &&
              f.dac_palette[30][2]==63u);
        session.host.defer_palette=0;
        CHECK(session.card.bank==0u && !(f.cr[0x35]&15u) &&
              !(f.cr[0x51]&12u) && !f.cr[0x6a]);
        /* Index-only post-switch diagnostic reads live state, not the
         * saved geometry, and changes neither VRAM nor cached bank. */
        {
            S3TrioLayout snap;
            unsigned writes=f.data_writes;
            f.sr[4]=0x0eu; f.gc[5]=0x40u; f.cr[0x0d]=0x17u;
            f.ci=0x19u; f.si=0x03u; f.gi=0x02u;
            CHECK(s3trio_snapshot_layout(&session.card,&snap));
            CHECK(snap.seq4==0x0eu && snap.gc5==0x40u && snap.cr0d==0x17u);
            CHECK(f.ci==0x19u && f.si==0x03u && f.gi==0x02u);
            CHECK(f.data_writes==writes && f.reads+f.writes==prev &&
                  !session.card.bank_valid && !session.card.layout.cr0d);
        }
        for(trial=0;trial<5u;++trial)
            CHECK(f.bytes[65536UL*trial+16u]==(trial==1u?a[42]:0x90u+trial));
        CHECK(!f.errors);
        {
            static rg_u8 expected[307200];
            PAL_ScreenBacking shadow;
            RG_Device reference,*screen=&session.host.device;
            unsigned physical_ops;
            memset(&shadow,0,sizeof(shadow));
            physical_ops=f.reads+f.writes;
            CHECK(pal_screen_backing_prepare(&shadow,screen,shadow_alloc,shadow_free));
            CHECK(f.reads+f.writes==physical_ops && !shadow.active);
            CHECK(!pal_screen_backing_activate(&shadow,shadow.epoch-1u));
            CHECK(f.reads+f.writes==physical_ops);
            CHECK(pal_screen_backing_activate(&shadow,shadow.epoch));
            CHECK(session.card.bank==0 && !(f.cr[0x35]&15u) &&
                  !(f.cr[0x51]&12u) && !f.cr[0x6a]);
            memcpy(expected,f.bytes,sizeof(expected));
            CHECK(rg_init(&reference,expected,640,480,640,sizeof(expected),RG_FMT_INDEX8));
            rg_software_fill(screen,240,102,48,3,0x71);
            rg_software_fill(&reference,240,102,48,3,0x71);
            CHECK(!memcmp(expected,f.bytes,sizeof(expected)));
            physical_ops=f.reads+f.writes;
            pal_screen_backing_suspend(&shadow);
            f.cr[0x31]=0; /* no packed CPU mapping during DOS */
            memset(f.bytes,0xa7,131072);
            memset(f.bytes+307200,0x63,sizeof(f.bytes)-307200);
            rg_software_blit(screen,screen,244,103,240,102,40,3,RG_ROP_XOR);
            rg_software_blit(&reference,&reference,244,103,240,102,40,3,RG_ROP_XOR);
            rg_software_line(screen,0,0,639,479,0x55);
            rg_software_line(&reference,0,0,639,479,0x55);
            CHECK(f.reads+f.writes==physical_ops && !f.errors);
            CHECK(pal_s3_session_resume(&session));
            CHECK(!pal_screen_backing_resume(&shadow,shadow.epoch-1u));
            CHECK(f.reads+f.writes==physical_ops);
            CHECK(pal_screen_backing_resume(&shadow,shadow.epoch));
            CHECK(!memcmp(expected,f.bytes,sizeof(expected)) && !f.errors);
            {
                rg_offset i;
                for(i=307200UL;i<sizeof(f.bytes);++i) CHECK(f.bytes[i]==0x63);
            }
            pal_screen_backing_release(&shadow);
            CHECK(screen->vram_context==session.hardware.context);
            puts("PASS: authoritative shadow with actual S3 bank callbacks, shared drawing and complete replay");
        }
        pal_s3_session_stop(&session);
        CHECK(vdd_step==4 && !vdd_errors && !session.vdd);
        CHECK(f.restores==1 && !session.host.running && !session.host.binding.active);
        vdd_step=0;
        setup(&s,&hw,&m); f.cr[0x36]=0x1e; f.alias_legacy=1;
        for(trial=0;trial<5u;++trial) f.bytes[65536UL*trial+16u]=(rg_u8)(0x70u+trial);
        CHECK(!pal_s3_session_start(&session,s.io,&profile,&vdd_ops,token));
        CHECK(!session.host.running && !session.host.binding.active &&
              f.restores==1 && f.bank_writes==1u && !f.word_writes);
        for(trial=0;trial<5u;++trial) CHECK(f.bytes[65536UL*trial+16u]==0x70u+trial);
        CHECK(vdd_step==4 && !vdd_errors && !session.vdd);
        for(trial=1;trial<=3u;++trial) {
            vdd_step=0; vdd_fail=trial;
            setup(&s,&hw,&m); f.cr[0x36]=0x1e;
            CHECK(!pal_s3_session_start(&session,s.io,&profile,&vdd_ops,token));
            CHECK(!session.host.running && !session.host.binding.active && !session.vdd);
            CHECK(vdd_step==(trial==1u?1u:4u) && !vdd_errors);
            CHECK(f.restores==(trial!=1u) && f.attempts==(trial!=1u));
        }
        vdd_step=vdd_fail=0;
        setup(&s,&hw,&m); f.cr[0x36]=0x1e; f.bad_layout=1;
        CHECK(!pal_s3_session_start(&session,s.io,&profile,&vdd_ops,token));
        CHECK(vdd_step==4 && !vdd_errors && f.restores==1 && !session.vdd);
        vdd_step=0;
        setup(&s,&hw,&m); f.cr[0x36]=0x1e;
        CHECK(pal_s3_session_start(&session,s.io,&profile,&vdd_ops,token));
        f.bad_layout=1;
        CHECK(!pal_s3_session_resume(&session) && !session.card.active);
        prev=f.reads+f.writes;
        session.hardware.write_byte(session.hardware.context,0,0xff);
        CHECK(f.reads+f.writes==prev);
        pal_s3_session_stop(&session);
        CHECK(vdd_step==4 && f.restores==1 && !vdd_errors);
        puts("PASS: S3 Enhanced OEM VDD lifecycle, failed begin/register/capture/mode, reentry and rollback");
        puts("PASS: legacy S3 banking, five-bank isolation, cross-bank block I/O, alias rejection and reversible smoke");
    }
    {
        static PAL_S3Session session;
        PAL_U32 token=0x12340020UL;
        rg_u8 saved[16];
        RG_Device *d,mem;
        RG_Brush brush;
        RG_Rect bounds;
        rg_u8 ram[16];
        unsigned x,y,reads,writes,trial;
        PAL_S3Profile profile={0x11UL,4096,PAL_S3_TRIAL_KEY,1,0,"",""};
        unsigned long i;
        for(trial=0;trial<5u;++trial) {
            setup(&s,&hw,&m); f.cr[0x36]=0x1e;
            if(trial==1u) s.io.in_word=0;
            if(trial==2u) f.stall=1;
            if(trial==3u) f.stall_after=1;
            if(trial==4u) f.wrong_engine=1;
            memset(f.bytes,0xa5,sizeof(f.bytes));
            profile.accel=trial==0u?2u:1u;
            CHECK(!pal_s3_session_start(&session,s.io,&profile,0,token));
            CHECK(!session.host.running && !session.host.binding.active);
            CHECK(f.attempts==(trial>=2u) && f.restores==(trial>=2u));
            if(trial==2u || trial==3u) CHECK(f.fault_notices==1u);
            if(trial==3u) CHECK(f.reset_writes==2u);
            if(trial==4u) {
                for(i=0;i<sizeof(f.bytes);++i) CHECK(f.bytes[i]==0xa5u);
                CHECK(!f.reset_writes && !f.fault_notices);
            }
        }
        setup(&s,&hw,&m); f.cr[0x36]=0x1e;
        for(y=0;y<2u;++y) for(x=0;x<8u;++x) {
            saved[y*8+x]=(rg_u8)(x+17*y+9);
            f.bytes[65534UL+640UL*y+x]=saved[y*8+x];
        }
        CHECK(pal_s3_session_start(&session,s.io,&profile,0,token));
        CHECK(session.card.engine.enabled && f.commands==3u &&
              !session.card.engine.fills && !session.card.engine.blits);
        for(y=0;y<2u;++y) for(x=0;x<8u;++x)
            CHECK(f.bytes[65534UL+640UL*y+x]==saved[y*8+x]);
        d=&session.host.device;
        reads=f.reads; writes=f.writes;
        CHECK(rg_gdi_blit_solid(d,10,10,30,20,0x00f00021UL,0x91));
        CHECK(pal_screen_host_bitblt(&session.host,token,12,12,token,10,10,20,10,0xcc0020UL));
        CHECK(f.reads==reads && f.writes==writes && f.commands==5u &&
              session.card.engine.fills==1UL && session.card.engine.blits==1UL);
        CHECK(f.bytes[6410UL]==0x91u && f.bytes[12UL*640+12]==0x91u);
        CHECK(rg_brush_realize_physical(RG_FMT_INDEX8,RG_BRUSH_SOLID,0x42,0,0,0,0,&brush));
        bounds.left=40; bounds.top=50; bounds.right=60; bounds.bottom=70;
        CHECK(pal_screen_host_rectangle(&session.host,token,bounds,0,0,&brush,13,2));
        CHECK(pal_screen_host_scanline(&session.host,token,51,61,70,0,0,&brush,13,2));
        CHECK(f.bytes[50UL*640+40]==0x42u && f.bytes[51UL*640+61]==0x42u &&
              f.commands==7u && session.card.engine.fills==3UL &&
              f.reads==reads && f.writes==writes);
        memset(ram,0xf3,sizeof(ram));
        CHECK(rg_init(&mem,ram,4,4,4,sizeof(ram),RG_FMT_INDEX8));
        CHECK(rg_gdi_blit_rop3(d,&mem,5,5,0,0,4,4,0xcc0020UL));
        CHECK(f.bytes[5UL*640+5]==0xf3u && f.commands==7u &&
              session.card.engine.fallbacks==1UL);
        CHECK(rg_gdi_blit_solid(d,-2,479,4,2,0x00f00021UL,0x88));
        CHECK(f.bytes[306560UL]==0x88u && session.card.engine.fallbacks==2UL);
        pal_s3_session_stop(&session);
        CHECK(f.restores==1 && !f.errors && !f.engine_err);
        puts("PASS: opt-in Win31 engine init, reversible GDI smoke, actual hardware dispatch, failed-start rollback");
    }
    {
        static PAL_S3Session session;
        static rg_u8 expected[307200],actual[307200];
        RG_Device reference,*d=&session.host.device;
        PAL_S3Profile profile={0x21UL,4096,PAL_S3_TRIAL_KEY,1,
                               PAL_S3_ENH_KEY,"VDDS3764.386","S3911GRB.3GR"};
        unsigned long i;
        unsigned rop,traffic,commands;
        vdd_step=0; vdd_shadow=1;
        setup(&s,&hw,&m); f.cr[0x36]=0x1e;
        f.wrong_engine=1;
        /* A mirror alone cannot pass startup; compare real hardware. */
        CHECK(!pal_s3_session_start(&session,s.io,&profile,&vdd_ops,0x12340020UL));
        CHECK(!session.host.running && f.restores==1);
        vdd_step=0;
        setup(&s,&hw,&m); f.cr[0x36]=0x1e;
        for(i=0;i<sizeof(expected);++i) f.bytes[i]=(rg_u8)(i^(i>>8));
        CHECK(pal_s3_session_start(&session,s.io,&profile,&vdd_ops,0x12340020UL));
        CHECK(session.card.engine.enabled && session.card.engine.mirror && f.commands==3);
        memcpy(expected,f.bytes,sizeof(expected));
        CHECK(rg_init(&reference,expected,640,480,640,sizeof(expected),RG_FMT_INDEX8));
        traffic=f.reads+f.writes;
        d->ops.fill(d,240,101,54,5,0x91);
        rg_software_fill(&reference,240,101,54,5,0x91);
        for(rop=0;rop<16;rop++) {
            d->ops.blit(d,d,244,102,240,101,40,4,rop);
            rg_software_blit(&reference,&reference,244,102,240,101,40,4,rop);
        }
        CHECK(f.reads+f.writes==traffic && f.commands==19);
        CHECK(!memcmp(expected,f.bytes,sizeof(expected)));
        for(i=0;i<sizeof(actual);i+=640UL) d->read_block(d->vram_context,i,actual+i,640);
        CHECK(!memcmp(expected,actual,sizeof(expected)));
        pal_screen_backing_suspend(&test_shadow);
        s3trio_pause_engine(&session.card);
        commands=f.commands; traffic=f.reads+f.writes;
        memset(f.bytes,0x55,131072);
        d->ops.fill(d,250,102,38,5,0x73);
        rg_software_fill(&reference,250,102,38,5,0x73);
        CHECK(f.commands==commands && f.reads+f.writes==traffic);
        CHECK(pal_s3_session_resume(&session));
        CHECK(!(f.cr[0x40]&1u));
        CHECK(s3trio_rearm_engine(&session.card,d));
        {
            unsigned words=f.word_writes;
            CHECK(s3trio_engine_capture_mode(&session.card));
            CHECK((f.cr[0x40]&1u) && (f.cr[0x50]&0xf1u)==0x40u &&
                  !(f.cr[0x35]&15u) && f.word_writes==words &&
                  !session.card.engine.enabled);
        }
        CHECK(session.card.engine.prepared && !session.card.engine.enabled);
        CHECK(pal_screen_backing_resume(&test_shadow,test_shadow.epoch));
        s3trio_publish_engine(&session.card);
        CHECK(session.card.engine.enabled);
        CHECK(!memcmp(f.bytes,expected,sizeof(expected)) && session.card.engine.rearms==1);
        traffic=f.reads+f.writes;
        d->ops.blit(d,d,242,103,250,102,30,4,RG_ROP_XOR);
        rg_software_blit(&reference,&reference,242,103,250,102,30,4,RG_ROP_XOR);
        CHECK(f.commands==commands+1 && f.reads+f.writes==traffic);
        CHECK(!memcmp(f.bytes,expected,sizeof(expected)));
        for(i=0;i<sizeof(actual);i+=640UL) d->read_block(d->vram_context,i,actual+i,640);
        CHECK(!memcmp(expected,actual,sizeof(expected)));
        /* Lose ownership both during register setup and just after CMD.
         * The logical XOR must occur once, regardless of submission. */
        for (rop=0;rop<2u;++rop) {
            unsigned words=f.word_writes,reads=f.word_reads;
            commands=f.commands;
            pause_card=&session.card; pause_port=rop?0x9ae8u:0xbae8u;
            d->ops.blit(d,d,242,103,250,102,30,4,RG_ROP_XOR);
            rg_software_blit(&reference,&reference,242,103,250,102,30,4,RG_ROP_XOR);
            CHECK(!pause_card && !session.card.engine.enabled && !test_shadow.online);
            CHECK(!session.card.engine.submitted && session.card.engine.interrupted==rop+1u);
            CHECK(f.commands==commands+rop && f.word_writes==words+(rop?8u:1u));
            CHECK(f.word_reads==reads+1u);
            memset(f.bytes,0xa7,131072);
            CHECK(pal_s3_session_resume(&session));
            CHECK(s3trio_rearm_engine(&session.card,d));
            CHECK(session.card.engine.prepared && !session.card.engine.enabled);
            CHECK(pal_screen_backing_resume(&test_shadow,test_shadow.epoch));
            s3trio_publish_engine(&session.card);
            CHECK(session.card.engine.enabled);
            CHECK(!memcmp(f.bytes,expected,sizeof(expected)));
        }
        CHECK(session.card.engine.rearms==3u);
        CHECK(!f.errors && !f.engine_err && !session.card.engine.fault);
        /* Callback-local timeout must not call the task-only notifier. */
        pal_screen_backing_suspend(&test_shadow);
        s3trio_pause_engine(&session.card);
        CHECK(pal_s3_session_resume(&session));
        f.stall=1;
        CHECK(!s3trio_rearm_engine(&session.card,d));
        CHECK(session.card.engine.fault && !session.card.engine.prepared &&
              !session.card.engine.enabled && !f.fault_notices);
        pal_s3_session_stop(&session);
        CHECK(!test_shadow.active && f.restores==1 && !vdd_errors);
        vdd_shadow=0;
        puts("PASS: Enhanced engine physical oracle, shadow coherence for all 16 ROPs, DOS overwrite, rearm and interrupted-command replay");
    }
    return 0;
}
