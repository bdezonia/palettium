/* SPDX-License-Identifier: Apache-2.0 */
#include <dos.h>
#include <i86.h>
#include <stdio.h>
#include <string.h>
#include "../windows/win31/pal_grab_text.h"
#include "../windows/win31/pal_grab_check.h"

static PAL_VddTextFrame snap;
extern unsigned long __far __cdecl pal_snap_font(void);
extern unsigned __far __cdecl pal_snap_send(unsigned long,unsigned,unsigned,unsigned,unsigned);

static unsigned long endpoint(unsigned id)
{
    union REGS in,out;
    struct SREGS seg;
    memset(&in,0,sizeof(in)); memset(&out,0,sizeof(out));
    segread(&seg);
    in.x.ax=0x1684; in.x.bx=id; seg.es=0;
    int86x(0x2f,&in,&out,&seg);
    return ((unsigned long)seg.es<<16)|out.x.di;
}

static int capture(void)
{
    volatile unsigned char __far *b=MK_FP(0x40,0);
    volatile unsigned char __far *v=MK_FP(0xb800,0);
    const unsigned char __far *font;
    unsigned long addr;
    unsigned i,j,position;
    if(b[0x49]!=3 || b[0x4a]!=80 || b[0x4b] || b[0x62] || b[0x84]!=24 ||
       b[0x4e] || b[0x4f] || b[0x85]!=16) return 0;
    addr=pal_snap_font();
    if(!(addr>>16) || (unsigned)addr>0xf000u) return 0;
    font=MK_FP((unsigned)(addr>>16),(unsigned)addr);
    for(i=0;i<256;++i)
        for(j=0;j<16;++j) snap.glyph[i][j]=font[i*16+j];
    if(!memcmp(snap.glyph['A'],snap.glyph[' '],16)) return 0;
    /* Use the ordinary VGA color defaults. Do not read DAC ports. */
    snap.pel_mask=255; snap.planes=15; snap.mode=8;
    for(i=0;i<16;++i) {
        snap.palette[i]=(unsigned char)i;
        for(j=0;j<3;++j)
            snap.dac[i][j]=(unsigned char)(((i&(4u>>j))?42:0)+(i>=8?21:0));
    }
    snap.dac[6][1]=21;
    for(i=0;i<4000;++i) snap.cells[i]=v[i];
    position=b[0x51]*80u+b[0x50];
    snap.cursor[0]=b[0x61]; snap.cursor[1]=b[0x60];
    snap.cursor[2]=(unsigned char)(position>>8); snap.cursor[3]=(unsigned char)position;
    for(i=0;i<4000;++i) if(snap.cells[i]!=v[i]) return 0;
    return b[0x49]==3 && !b[0x62] && position==b[0x51]*80u+b[0x50];
}

static unsigned pair(unsigned i)
{
    const unsigned char *p=(const unsigned char *)&snap;
    unsigned result=0;
    if(i<sizeof(snap)) result=p[i];
    if(i+1<sizeof(snap)) result|=(unsigned)p[i+1]<<8;
    return result;
}

#include <conio.h>
#include <time.h>
#include "../windows/win31/pal_live.h"

static int send_frame(unsigned long entry)
{
    unsigned i;

    for(i=0;i<sizeof(snap);i+=6)
        if(pal_snap_send(entry,i,pair(i),pair(i+2),pair(i+4))!=0x3652u) return 0;
    return 1;
}

static int publish(unsigned long entry)
{
    return entry==endpoint(0x7e51) && entry!=endpoint(10) && send_frame(entry);
}

#include "palwatch.h"

static void hold_frame(void)
{
    union REGS in,out;
    time_t start=time(NULL);
    memset(&in,0,sizeof(in));
    in.x.ax=0x1680;
    while(time(NULL)-start<2) int86(0x2f,&in,&out);
}

/* No DOS observer in this path. After arming, the workload touches
 * only the text row and BIOS clock until all three labels are gone. */
static int auto_run(unsigned long entry,unsigned long seed)
{
    FILE *out;
    unsigned arm,stop=0,stats[4],i;
    int workload=-1,ok;
    if(entry!=endpoint(0x7e51) || entry==endpoint(10)) return 5;
    arm=pal_snap_send(entry,0xfff0u,(unsigned)seed,(unsigned)(seed>>16),0);
    if(arm==0x3701u) {
        workload=pal_spin(1);
        stop=pal_snap_send(entry,0xfff1u,0,0,0);
    }
    for(i=0;i<4;++i) stats[i]=pal_snap_send(entry,0xfff2u+i,0,0,0);
    out=fopen("A:\\PALDISP.TXT","a");
    if(!out) { puts("Cannot append PALDISP.TXT"); return 4; }
    ok=fprintf(out,"DOS AUTO arm=%04X work=%d stop=%04X fires=%u events=%u changes=%u stage=%u\n",
               arm,workload,stop,stats[0],stats[1],stats[2],stats[3])>0;
    if(fclose(out) || !ok) return 4;
    if(workload || stop!=0x3702u || stats[3] || stats[2]<3) {
        puts("INCOMPLETE - close PALGRAB and return PALDISP.TXT"); return 5;
    }
    puts("AUTO DONE - close PALGRAB with Alt+F4.");
    return 0;
}

int pal_snapshot(int live)
{
    unsigned long entry=endpoint(0x7e51);
    unsigned i;
    unsigned long seed;
    FILE *f;
    if(!(entry>>16) || entry==endpoint(10) || entry!=endpoint(0x7e51) ||
       pal_snap_send(entry,0xffffu,0,0,0)!=0x3652u) {
        puts("STOP: PALPM v0362 V86 entry unavailable"); return 1;
    }
    if(live==5) puts("AUTO - start PALGRAB /AUTO. Return here and press SPACE. Wait for DONE.");
    else if(live==4) puts("TICK - start PALGRAB /TICK, return here and press SPACE.");
    else if(live==3) puts("BUSY - start PALGRAB /BUSY, return here and press SPACE.");
    else if(live==2) puts("WATCH - start PALGRAB /WATCH. Type EXIT in the child to finish.");
    else if(live) puts("LIVE READY - start PALGRAB /LIVE, then return here and press SPACE.");
    else puts("PALETTIUM v0362 - DOS window snapshot");
    fflush(stdout);
    if(!capture()) {
        puts("STOP: need stable VGA 80x25 mode 3 page zero and BIOS 8x16 font"); return 2;
    }
    if(!publish(entry)) { puts("STOP: initial upload failed"); return 3; }
    seed=pal_frame_check(&snap);
    f=fopen("A:\\PALDISP.TXT","w");
    if(!f) { puts("Cannot write A:\\PALDISP.TXT"); return 4; }
    i=fprintf(f,live==5?"PALDISP v0370 AUTO %08lX\n":live==4?"PALDISP v0369 TICK %08lX\n":live==3?"PALDISP v0368 BUSY %08lX\n":live==2?"PALDISP v0366 WATCH %08lX\n":live?"PALDISP v0365 LIVE %08lX\n":"PALDISP v0362 DOS %08lX\n",seed)>0;
    if(fclose(f) || !i) { puts("Report write failed"); return 4; }
    if(live) {
        int key;
        if(live!=5) puts("Waiting for SPACE (Esc cancels).");
        do { key=getch(); } while(key!=27 && key!=' ');
        if(key==27) return 1;
        if(live==5) return auto_run(entry,seed);
        if(live>=2) return watch_shell(entry,seed,live-2);
        for(i=1;i<=PAL_LIVE_COUNT;++i) {
            printf("PAL LIVE %02u / 10%s\n",i,i==PAL_LIVE_COUNT?" - COMPLETE":"");
            fflush(stdout);
            if(!capture()) { puts("STOP: unstable video mode"); break; }
            pal_live_stamp(&snap,seed,i);
            if(!publish(entry)) { puts("STOP: upload failed"); break; }
            hold_frame();
        }
        f=fopen("A:\\PALDISP.TXT","a");
        if(!f) return 4;
        key=fprintf(f,"DOS sent=%u/10\n",i-1)>0;
        if(fclose(f) || !key) return 4;
        if(i<=PAL_LIVE_COUNT) return 3;
        puts("DONE - switch to PALGRAB and close it with Alt+F4.");
        return 0;
    }
    puts("PASS: DOS snapshot sent. Run A:\\PALGRAB.EXE /DOS in Program Manager.");
    return 0;
}
