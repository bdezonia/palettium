/* Palettium S3 Trio64 DOS-only diagnostic. Use a recoverable VM,
 * original Trio64, booted to mode 03h. No Windows or VESA calls. */
#include <stdio.h>
#include <string.h>
#include <conio.h>
#include <dos.h>
#include "s3trio.h"

static S3TrioState card;
static RG_Device device;
static RG_Hardware hardware;
static RG_HwBinding binding;
static unsigned actual_mode;
static rg_offset failed_offset;
static unsigned failed_expected,failed_actual;

static rg_u8 port_in(void *ctx,unsigned p)
{
    (void)ctx; return (rg_u8)inp(p);
}
static void port_out(void *ctx,unsigned p,rg_u8 v)
{
    (void)ctx; outp(p,v);
}
static unsigned word_in(void *ctx,unsigned p)
{
    (void)ctx; return (unsigned)inpw(p);
}
static void word_out(void *ctx,unsigned p,unsigned v)
{
    (void)ctx; outpw(p,v);
}
static rg_u8 mem_read(void *ctx,unsigned off)
{
    const rg_u8 __far *p=(const rg_u8 __far *)MK_FP(0xa000,off);
    (void)ctx; return *p;
}
static void mem_write(void *ctx,unsigned off,rg_u8 v)
{
    rg_u8 __far *p=(rg_u8 __far *)MK_FP(0xa000,off);
    (void)ctx; *p=v;
}
static void block_read(void *ctx,unsigned off,rg_u8 *out,unsigned n)
{
    const rg_u8 __far *p=(const rg_u8 __far *)MK_FP(0xa000,off);
    (void)ctx;
    /* Never increment a far aperture pointer across 64K. */
    while(n) { *out++=*p; if(--n) ++p; }
}
static void block_write(void *ctx,unsigned off,const rg_u8 *in,unsigned n)
{
    rg_u8 __far *p=(rg_u8 __far *)MK_FP(0xa000,off);
    (void)ctx;
    while(n) { *p=*in++; if(--n) ++p; }
}
static unsigned current_mode(void)
{
    union REGS r;
    memset(&r,0,sizeof(r)); r.h.ah=0x0f;
    int86(0x10,&r,&r); return r.h.al&0x7fu;
}
static void bios_mode(unsigned n)
{
    union REGS r;
    memset(&r,0,sizeof(r)); r.h.al=(rg_u8)n;
    int86(0x10,&r,&r);
}
static int set_mode(void *ctx,unsigned n)
{
    (void)ctx; bios_mode(n); actual_mode=current_mode();
    return actual_mode==n;
}
static void restore(void *ctx)
{
    (void)ctx; bios_mode(3);
}
static void identity_report(FILE *f,const S3TrioIdentity *id)
{
    fprintf(f,"CRTC=%03X CR30=%02X ID=%02X%02X REV=%02X CR36=%02X VRAM=%lu KiB\n",
        id->crtc,id->chip,id->id_hi,id->id_lo,id->revision,id->config,
        id->reported_bytes/1024UL);
}
static void layout_report(FILE *f,const S3TrioLayout *l)
{
    fprintf(f,"CR01=%02X CR07=%02X CR12=%02X CR13=%02X CR31=%02X CR35=%02X\n",
        l->cr01,l->cr07,l->cr12,l->cr13,l->cr31,l->cr35);
    fprintf(f,"CR3A=%02X CR43=%02X CR51=%02X CR53=%02X CR58=%02X CR5E=%02X\n",
        l->cr3a,l->cr43,l->cr51,l->cr53,l->cr58,l->cr5e);
    fprintf(f,"CR67=%02X CR6A=%02X SR04=%02X GC05=%02X GC06=%02X height=%u pitch=%u\n",
        l->cr67,l->cr6a,l->seq4,l->gc5,l->gc6,l->height,l->stride);
}
/* Give each bank a distinct first and last visible byte; read back
 * after ALL writes to catch aliased banks, including bank zero. */
static int bank_test(void)
{
    unsigned i,v;
    static const rg_offset offsets[]={
        0UL,65535UL,65536UL,131071UL,131072UL,196607UL,
        196608UL,262143UL,262144UL,307199UL
    };
    for(i=0;i<sizeof(offsets)/sizeof(offsets[0]);++i)
        hardware.write_byte(hardware.context,offsets[i],(rg_u8)(0x31u+i*17u));
    for(i=0;i<sizeof(offsets)/sizeof(offsets[0]);++i) {
        v=hardware.read_byte(hardware.context,offsets[i]);
        if(v!=0x31u+i*17u) {
            failed_offset=offsets[i]; failed_expected=0x31u+i*17u; failed_actual=v;
            return 0;
        }
    }
    return 1;
}
/* Compare accelerated output with the shared software renderer in
 * a small RAM fixture. All operations stay within the visible surface;
 * the test region crosses a 64K bank boundary. */
#define TEST_W 32u
#define TEST_H 20u
#define TEST_X 35u
#define TEST_Y 95u
static rg_u8 reference[TEST_W*TEST_H],row[TEST_W];
static unsigned cases,failed_case;
static int match_reference(void)
{
    unsigned x,y;
    if(card.engine.fault) return 0;
    for(y=0;y<TEST_H;++y) {
        rg_offset off=(rg_offset)(TEST_Y+y)*640UL+TEST_X;
        device.read_block(device.vram_context,off,row,TEST_W);
        for(x=0;x<TEST_W;++x) if(row[x]!=reference[y*TEST_W+x]) {
            failed_offset=off+x; failed_expected=reference[y*TEST_W+x];
            failed_actual=row[x]; return 0;
        }
    }
    ++cases; return 1;
}
static void seed(void)
{
    unsigned x,y;
    for(y=0;y<TEST_H;++y) {
        for(x=0;x<TEST_W;++x)
            reference[y*TEST_W+x]=(rg_u8)(x*37u+y*19u+x*y);
        device.write_block(device.vram_context,
            (rg_offset)(TEST_Y+y)*640UL+TEST_X,reference+y*TEST_W,TEST_W);
    }
}
static int engine_test(void)
{
    RG_Device oracle;
    unsigned rop,dir;
    int sx,sy,dx,dy;
    if(!rg_init(&oracle,reference,TEST_W,TEST_H,TEST_W,sizeof(reference),
                RG_FMT_INDEX8)) return 0;
    seed(); failed_case=1;
    device.ops.fill(&device,TEST_X+3,TEST_Y+3,21,11,0x5a);
    rg_software_fill(&oracle,3,3,21,11,0x5a);
    if(!match_reference()) return 0;
    device.ops.fill(&device,TEST_X+31,TEST_Y+19,1,1,0xc3);
    rg_software_fill(&oracle,31,19,1,1,0xc3);
    if(!match_reference()) return 0;
    for(rop=0;rop<16u;++rop) for(dir=0;dir<6u;++dir) {
        seed();
        sx=(dir&1u)?3:8; dx=(dir&1u)?8:3;
        sy=(dir&2u)?2:6; dy=dir<4u?((dir&2u)?6:2):sy;
        failed_case=2u+rop*6u+dir;
        device.ops.blit(&device,&device,TEST_X+dx,TEST_Y+dy,
            TEST_X+sx,TEST_Y+sy,20,12,rop);
        rg_software_blit(&oracle,&oracle,dx,dy,sx,sy,20,12,rop);
        if(!match_reference()) return 0;
    }
    /* Clipping and cross-device transfers intentionally remain software. */
    failed_case=98;
    device.ops.fill(&device,-2,479,4,3,0x66);
    if(hardware.read_byte(hardware.context,306560UL)!=0x66u ||
       hardware.read_byte(hardware.context,306561UL)!=0x66u) return 0;
    device.ops.blit(&device,&oracle,TEST_X,TEST_Y,0,0,
                    TEST_W,TEST_H,RG_ROP_COPY);
    if(!match_reference()) return 0;
    return card.engine.fills==2UL && card.engine.blits==90UL &&
           card.engine.fallbacks==2UL && !card.engine.fault;
}
static void engine_report(FILE *f)
{
    S3TrioEngine *e=&card.engine;
    fprintf(f,"ENGINE stage=%u fault=%u submitted=%u status=%04X\n",
        e->stage,e->fault,e->submitted,e->last_status);
    fprintf(f,"CR40=%02X->%02X CR50=%02X->%02X ADVFUNC=%04X->%04X\n",
        e->cr40_before,e->cr40_after,e->cr50_before,e->cr50_after,
        e->adv_before,e->adv_after);
    fprintf(f,"Fills=%lu Blits=%lu Fallbacks=%lu comparisons=%u\n",
        e->fills,e->blits,e->fallbacks,cases);
}
static void draw(void)
{
    unsigned i,x,y;
    for(i=0;i<256u;++i)
        rg_hw_palette(&binding,i,(rg_u8)(((i>>5)&7u)*255u/7u),
           (rg_u8)(((i>>2)&7u)*255u/7u),(rg_u8)((i&3u)*85u));
    /* 16x16 color swatches, using the selected RG_Ops backend.
     * Cross-bank fills, a shared overlap copy and diagonal lines. */
    for(y=0;y<16u;++y) for(x=0;x<16u;++x)
        device.ops.fill(&device,(int)(x*40u),(int)(y*30u),40,30,y*16u+x);
    device.ops.blit(&device,&device,40,40,0,0,240,100,RG_ROP_COPY);
    device.ops.line(&device,0,0,639,479,255u);
    device.ops.line(&device,639,0,0,479,255u);
}
static void wait_quit(void)
{
    int k;
    for(;;) {
        k=getch();
        if(k==0 || k==0xe0) { (void)getch(); continue; }
        if(k=='q' || k=='Q') return;
    }
}
int main(int argc,char **argv)
{
    S3TrioPort io;
    S3TrioIdentity id;
    RG_Mode mode;
    FILE *f;
    int detected,ok=0,bank_ok=0,run,accel,engine_ok=0;
    if(argc!=2 || (strcmp(argv[1],"INFO") && strcmp(argv[1],"DRAW") && strcmp(argv[1],"ACCEL"))) {
        puts("Usage: S3TEST INFO | DRAW | ACCEL (original S3 Trio64, DOS text mode)");
        return 2;
    }
    accel=!strcmp(argv[1],"ACCEL");
    run=accel || !strcmp(argv[1],"DRAW");
    f=fopen("PALS3.TXT","w");
    if(!f) {puts("Cannot create PALS3.TXT");return 2;}
    memset(&io,0,sizeof(io));
    io.in_port=port_in; io.out_port=port_out;
    io.mem_read=mem_read; io.mem_write=mem_write;
    io.mem_read_block=block_read; io.mem_write_block=block_write;
    io.set_mode=set_mode; io.restore=restore;
    io.in_word=word_in; io.out_word=word_out;
    fprintf(f,"PALETTIUM S3 DOS PROBE v0179\n");
    detected=s3trio_identify(&io,&id);
    identity_report(f,&id); identity_report(stdout,&id);
    fprintf(f,"Identity %s, current BIOS mode %02X\n",detected?"PASS":"REFUSED",current_mode());
    fflush(f);
    if(!run || !detected || current_mode()!=3u) {
        if(run) fprintf(f,"%s refused: require matching ID and DOS mode 03h\n", argv[1]);
        fclose(f);
        puts("See PALS3.TXT");
        return detected && !run?0:1;
    }
    puts("Trying S3 native BIOS 69h; if picture appears, press Q to exit.");
    mode.width=640; mode.height=480; mode.format=RG_FMT_INDEX8;
    mode.stride=0; mode.capacity=0;
    s3trio_setup(&card,io); s3trio_make_hardware(&card,&hardware);
    ok=rg_hw_open(&binding,&device,&hardware,&mode);
    if(ok) {
        bank_ok=bank_test();
        if(bank_ok && accel && s3trio_enable_engine(&card,&device))
            engine_ok=engine_test();
        if(bank_ok && (!accel || engine_ok)) {
            draw();
            if(!card.engine.fault) wait_quit();
            else engine_ok=0;
        }
        rg_hw_close(&binding);
    }
    fprintf(f,"Requested=69 actual=%02X stage=%u open=%d\n",actual_mode,card.stage,ok);
    identity_report(f,&card.id); layout_report(f,&card.layout);
    fprintf(f,"Bank isolation %s",bank_ok?"PASS":"NOT PASSED");
    if(ok && !bank_ok) fprintf(f," offset=%lu expected=%02X actual=%02X",
          failed_offset,failed_expected,failed_actual);
    fprintf(f,"\n");
    if(accel) {
        engine_report(f);
        fprintf(f,"Engine validation %s",engine_ok?"PASS":"FAIL/REFUSED");
        if(!engine_ok) fprintf(f," case=%u offset=%lu expected=%02X actual=%02X",
            failed_case,failed_offset,failed_expected,failed_actual);
        fprintf(f,"\n");
    }
    fprintf(f,"Restored BIOS mode=%02X\n",current_mode());
    fclose(f);
    printf("%s %s, see PALS3.TXT\n",accel?"ACCEL":"DRAW",
           ok && bank_ok && (!accel || engine_ok)?"PASS":"REFUSED/FAILED");
    return ok && bank_ok && (!accel || engine_ok) && current_mode()==3u?0:1;
}
