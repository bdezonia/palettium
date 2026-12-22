/* SPDX-License-Identifier: Apache-2.0 */
#include <dos.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "../windows/win31/vxd/pal_post_probe.h"

typedef struct Reply {
    unsigned stage,detail;
    unsigned long ticket;
} Reply;

static int request(unsigned op,Reply *reply)
{
    union REGS r;
    memset(&r,0,sizeof(r));
    r.x.ax=PAL_POST_AX; r.x.bx=PAL_POST_BX; r.x.cx=PAL_POST_CX;
    r.x.dx=PAL_POST_DX; r.x.si=PAL_POST_VERSION; r.x.di=op;
    int86(0x2f,&r,&r);
    if(r.x.ax!=PAL_POST_REPLY || r.x.bx!=PAL_POST_VERSION) return 0;
    reply->ticket=((unsigned long)r.x.si<<16)|r.x.dx;
    reply->stage=r.x.cx;
    reply->detail=r.x.di;
    return 1;
}

static const char *page_result(unsigned status)
{
    switch(status) {
    case PAL_PAGE_RW: return "writable";
    case PAL_PAGE_RO: return "read-only";
    case PAL_PAGE_ZERO: return "zero PTE";
    case PAL_PAGE_ABSENT: return "nonzero absent PTE";
    case PAL_PAGE_FAILED: return "query failed";
    case PAL_PAGE_INVALID: return "invalid alias";
    case PAL_PAGE_CHANGED: return "changed";
    default: return "unavailable";
    }
}

static int mapped(unsigned state)
{
    return state==PAL_PAGE_RW || state==PAL_PAGE_RO;
}

static const char *compare_pages(unsigned a,unsigned b,unsigned match)
{
    if(!mapped(a) || !mapped(b)) return "unknown";
    return match?"same":"different";
}

static int report_stage(FILE *f,const char *name,unsigned sample,unsigned bits)
{
    unsigned sys=sample&7u;
    unsigned guest=(sample>>PAL_GUEST_SHIFT)&7u;
    unsigned low=(sample>>PAL_LOW_SHIFT)&7u;
    const char *current="other";
    fprintf(f,"%s [%04X]\n",name,sample);
    if(!sample || (sample&PAL_REENTERED)) {
        fputs(sample?"  VMM reentry\n":"  No matching guest event\n",f);
        return 0;
    }
    if(sample&PAL_CONTEXT_CHANGED) current="unstable";
    else if(sample&PAL_CURRENT_SYSTEM) current="system";
    else if(sample&PAL_CURRENT_GUEST) current="guest";
    fprintf(f,"  Current=%s SystemHigh=%s GuestHigh=%s Low=%s\n",
            current,page_result(sys),page_result(guest),page_result(low));
    fprintf(f,"  System/Guest=%s Low/System=%s Low/Guest=%s\n",
            compare_pages(sys,guest,sample&PAL_SAME_HIGH),
            compare_pages(low,sys,sample&PAL_LOW_SYSTEM),
            compare_pages(low,guest,sample&PAL_LOW_GUEST));
    if(sys==PAL_PAGE_ABSENT)
        fprintf(f,"  AccessClear=%u UpperMatchStartup=%u UpperMatchGuest=%u TagA00=%u\n",
                !!(bits&PAL_ACCESS_CLEAR),!!(bits&PAL_START_BITS),
                !!(bits&PAL_GUEST_BITS),!!(bits&PAL_DESCRIPTOR_TAG));
    return sys==PAL_PAGE_ABSENT && guest==PAL_PAGE_RW && low==PAL_PAGE_RW &&
           (sample&PAL_CURRENT_GUEST) && (sample&PAL_LOW_GUEST) &&
           !(sample&PAL_CONTEXT_CHANGED) &&
           bits==(PAL_ACCESS_CLEAR|PAL_START_BITS|PAL_GUEST_BITS);
}

static const char *reference_status(unsigned code)
{
    switch(code) {
    case PAL_REF_NONE: return "no sample";
    case PAL_REF_OK: return "verified";
    case PAL_REF_CONTEXT: return "system VM not current or reentry";
    case PAL_REF_ALIAS: return "invalid system alias";
    case PAL_REF_SETUP_FAILED: return "initial system/low mismatch or unavailable";
    default: return "unknown";
    }
}

static int bda_report(const char *path)
{
    union REGS r;
    FILE *f;
    int passed=0;
    const char *result="NO V0328 PROBE REPLY";
    f=fopen(path,"w");
    if(!f) { puts("Cannot create report"); return 2; }
    puts("PALDISP v0328 - DOS BIOS page isolation");
    fputs("PALDISP v0328\n",f);
    memset(&r,0,sizeof(r));
    r.x.ax=PAL_POST_AX; r.x.bx=PAL_POST_BX; r.x.cx=PAL_POST_CX;
    r.x.dx=PAL_POST_DX; r.x.si=PAL_BDA_VERSION; r.x.di=PAL_BDA_QUERY;
    int86(0x2f,&r,&r);
    if(r.x.ax==PAL_POST_REPLY && r.x.bx==PAL_BDA_VERSION) {
        unsigned refs=r.x.si;
        fprintf(f,"Startup reference [%04X] %s\n",refs,reference_status(refs>>12));
        passed=(refs>>12)==PAL_REF_OK;
        passed&=report_stage(f,"VM_Critical_Init",r.x.cx,(refs>>8)&15u);
        passed&=report_stage(f,"VM_Init",r.x.dx,(refs>>4)&15u);
        passed&=report_stage(f,"DOS",r.x.di,refs&15u);
        result=passed?"OBSERVED: INSTANCE SWITCH PATTERN AT ALL THREE STAGES":
                      "OBSERVED: SEE BIOS PAGE REPORT";
    }
    puts(result);
    fprintf(f,"%s\n",result);
    if(fclose(f)!=0) { puts("Cannot finish report"); return 2; }
    return r.x.ax==PAL_POST_REPLY && r.x.bx==PAL_BDA_VERSION?0:1;
}

/* Two pre-existing windowed DOS VMs. Each opens the shared report only
 * between turns. Never retain a DOS file handle while waiting for input.
 * Page 7 cursor is inside the 449h instance item. Page 0 stays active. */
#if defined(__WATCOMC__) || defined(PAL_SWITCH_MODEL)
#include <conio.h>
#ifdef __WATCOMC__
#include <i86.h>
#endif
#define TURN_PATH "A:\\PALDISP.TXT"
#define TURN_A "v0331 A armed"
#define TURN_B "v0331 B armed"
#define TURN_BACK "v0331 A restored"

static unsigned cursor_call(unsigned op,union REGS *reply)
{
    union REGS in;
    memset(&in,0,sizeof(in));
    in.x.ax=PAL_POST_AX; in.x.bx=PAL_POST_BX; in.x.cx=PAL_POST_CX;
    in.x.dx=PAL_POST_DX; in.x.si=PAL_CURSOR_VERSION; in.x.di=op;
    int86(0x2f,&in,reply);
    return reply->x.ax==PAL_POST_REPLY && reply->x.bx==PAL_CURSOR_VERSION?
           reply->x.si:0;
}

static int read_high(unsigned op,unsigned char *b)
{
    union REGS r;
    unsigned status=cursor_call(op,&r);
    if((status&0xff00u)!=0x100u) return 0;
    b[0]=(unsigned char)r.x.cx; b[1]=(unsigned char)(r.x.cx>>8);
    b[2]=(unsigned char)r.x.dx; b[3]=(unsigned char)(r.x.dx>>8);
    b[4]=(unsigned char)r.x.di; b[5]=(unsigned char)(r.x.di>>8);
    b[6]=(unsigned char)status;
    return 1;
}

static void report_high(FILE *f,const char *stage,const unsigned char *b)
{
    unsigned i;
    fprintf(f,"%s 0484-048A",stage);
    for(i=0;i<7;++i) fprintf(f," %02X",(unsigned)b[i]);
    fprintf(f," rows=%u height=%u\n",(unsigned)b[0]+1u,
            (unsigned)b[1]+((unsigned)b[2]<<8));
}

static int creation_report(void)
{
    volatile unsigned short __far *cursor=MK_FP(0x40,0x5e);
    volatile unsigned char __far *page=MK_FP(0x40,0x62);
    volatile unsigned char __far *mode=MK_FP(0x40,0x49);
    union REGS r;
    unsigned saved,seen,restored,flags,i;
    volatile unsigned char __far *high=MK_FP(0x40,0x84);
    unsigned char before[7],critical[7],init[7],after[7];
    int have_critical,have_init;
    int key;
    const char *result;
    FILE *f;
    puts("PALDISP v0333 - new DOS window cursor");
    memset(&r,0,sizeof(r));
    r.x.ax=0x1600;
    int86(0x2f,&r,&r);
    if((r.x.ax&0xffu)!=3 || *mode!=3 || *page!=0 || *cursor==PAL_CURSOR_MARK) {
        puts("Need Enhanced mode, text page 0 and an unused marker."); return 2;
    }
    for(i=0;i<7;++i) before[i]=high[i];
    saved=*cursor;
    *cursor=PAL_CURSOR_MARK;
    if(cursor_call(PAL_CURSOR_ARM,&r)!=1) {
        *cursor=saved;
        puts("ARM refused. Check v0333 PALDISP.386 and use a fresh prompt.");
        return 2;
    }
    puts("Open ONE new windowed DOS prompt. Leave it at the prompt.");
    puts("Return here and press Enter. Esc cancels.");
    fflush(stdout);
    do { key=getch(); } while(key!=13 && key!=27);
    have_critical=read_high(PAL_HIGH_CRITICAL,critical);
    have_init=read_high(PAL_HIGH_INIT,init);
    flags=cursor_call(PAL_CURSOR_END,&r);
    for(i=0;i<7;++i) after[i]=high[i];
    seen=*cursor;
    *cursor=saved;
    restored=*cursor;
    if(key==27) { puts("Canceled."); return 1; }
    if(seen!=PAL_CURSOR_MARK || restored!=saved || ((flags&8u) && r.x.di!=seen))
        result="WARNING: original window cursor mismatch";
    else if(flags!=15u || !have_critical || !have_init) result="INCOMPLETE: missing or unstable sample";
    else if(r.x.cx==PAL_CURSOR_MARK || r.x.dx==PAL_CURSOR_MARK)
        result="OBSERVED: marker present during startup";
    else result="OBSERVED: marker absent at both startup stages";
    f=fopen(TURN_PATH,"w");
    if(!f) { puts("Cannot create " TURN_PATH); return 2; }
    fprintf(f,"PALDISP v0333 flags=%04X\n",flags);
    fprintf(f,"A saved=%04X armed=%04X DOS=%04X restored=%04X\n",
            saved,PAL_CURSOR_MARK,seen,restored);
    if(flags&2u) fprintf(f,"B VM_Critical_Init=%04X\n",r.x.cx);
    if(flags&4u) fprintf(f,"B VM_Init=%04X\n",r.x.dx);
    if(flags&8u) fprintf(f,"A VxD return=%04X\n",r.x.di);
    report_high(f,"A before",before);
    if(have_critical && (flags&2u)) report_high(f,"B critical",critical);
    if(have_init && (flags&4u)) report_high(f,"B init",init);
    report_high(f,"A after",after);
    fprintf(f,"A high bytes %s\n",memcmp(before,after,7)?"changed":"unchanged");
    fprintf(f,"%s\n",result);
    key=ferror(f);
    if(fclose(f) || key) { puts("Report write failed."); return 2; }
    puts(result);
    return result[0]=='O'?0:1;
}

static int turn_ready(unsigned count)
{
    FILE *f=fopen(TURN_PATH,"r");
    char line[80];
    unsigned i;
    int ok=1;
    if(!f) return 0;
    for(i=0;i<count;++i) {
        const char *wanted=i==0?TURN_A:i==1?TURN_B:TURN_BACK;
        if(!fgets(line,sizeof(line),f) || strncmp(line,wanted,strlen(wanted)) ||
           line[strlen(wanted)]!=' ') { ok=0; break; }
    }
    if(fgetc(f)!=EOF || ferror(f)) ok=0;
    fclose(f);
    return ok;
}

static int turn_log(int first,const char *step,unsigned old,unsigned value)
{
    FILE *f=fopen(TURN_PATH,first?"w":"a");
    int ok;
    if(!f) return 0;
    ok=fprintf(f,"%s old=%04X value=%04X\n",step,old,value)>0;
    return fclose(f)==0 && ok;
}

static int switch_report(int second)
{
    union REGS r;
    volatile unsigned short __far *cursor=MK_FP(0x40,0x5e);
    volatile unsigned char __far *page=MK_FP(0x40,0x62);
    volatile unsigned char __far *mode=MK_FP(0x40,0x49);
    unsigned marker=second?0x0d29u:0x0713u;
    unsigned old,seen,restored;
    int ready,ok,key;
    const char *result;
    puts(second?"PALDISP v0331 - window B":"PALDISP v0331 - window A");
    memset(&r,0,sizeof(r));
    r.x.ax=0x1600;
    int86(0x2f,&r,&r);
    if((r.x.ax&0xffu)!=3 || *mode!=3 || *page!=0) {
        puts("Use Windows 3.1 Enhanced, mode 3, page 0."); return 2;
    }
    if(second && !turn_ready(1)) {
        puts("Start /A in the other window first."); return 2;
    }
    old=*cursor;
    if(old==0x0713u || old==0x0d29u) {
        puts("INCONCLUSIVE: cursor already matches a marker.");
        if(second) turn_log(0,"B collision",old,old);
        return 1;
    }
    *cursor=(unsigned short)marker;
    if(*cursor!=marker || !turn_log(!second,second?TURN_B:TURN_A,old,marker)) {
        *cursor=(unsigned short)old;
        puts("Cannot arm marker or write " TURN_PATH); return 2;
    }
    puts(second?"Switch to A and press Enter there. Then return here and press Enter.":
                "Run /B in the other open prompt. Then return here and press Enter.");
    puts("Esc cancels and restores this cursor.");
    fflush(stdout);
    do { key=getch(); } while(key!=13 && key!=27);
    seen=*cursor;
    *cursor=(unsigned short)old;
    restored=*cursor;
    ready=key==13 && turn_ready(second?3u:2u);
    ok=ready && *mode==3 && *page==0 && seen==marker && restored==old;
    result=ok?(second?"PASS: A AND B CURSORS PRESERVED":TURN_BACK):
              (!ready?"INCOMPLETE: canceled or wrong order":"FAIL: cursor or video state changed");
    if(!turn_log(0,result,old,seen) ||
       (second && !turn_log(0,"B readback after restore",old,restored))) {
        puts("Cannot update " TURN_PATH); return 2;
    }
    printf("Saved=%04X marker=%04X seen=%04X restored=%04X\n",old,marker,seen,restored);
    puts(result);
    if(!second) puts("Return to B and press Enter there if it is waiting.");
    return ok?0:1;
}
#endif

int main(int argc,char **argv)
{
    union REGS r;
    Reply reply;
    unsigned long ticket;
    int matched,passed=0;
    time_t start,now;
    FILE *f;
    const char *result;
#if defined(__WATCOMC__) || defined(PAL_SWITCH_MODEL)
    if(argc==2 && (!strcmp(argv[1],"/NEW") || !strcmp(argv[1],"/new"))) return creation_report();
    if(argc==2 && (!strcmp(argv[1],"/A") || !strcmp(argv[1],"/a"))) return switch_report(0);
    if(argc==2 && (!strcmp(argv[1],"/B") || !strcmp(argv[1],"/b"))) return switch_report(1);
#endif
    if((argc==2 || argc==3) && (!strcmp(argv[1],"/BDA") || !strcmp(argv[1],"/bda")))
        return bda_report(argc==3?argv[2]:"PALDISP.TXT");
    if(argc>2) { puts("Usage: PALDISP [/BDA] [report-path] or PALDISP /A /B /NEW (choose one)"); return 2; }
    f=fopen(argc==2?argv[1]:"PALDISP.TXT","w");
    if(!f) { puts("Cannot create report"); return 2; }
    puts("PALDISP v0320 - two concurrent DOS VM timers");
    puts("Visible test line: 0123456789 ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    fflush(stdout);
    memset(&reply,0,sizeof(reply));
    matched=request(PAL_POST_PAIR,&reply);
    ticket=reply.ticket;
    start=time(NULL);
    while(matched && ticket && reply.ticket==ticket &&
          (reply.stage==PAL_POST_WAIT_TIMER || reply.stage==PAL_POST_QUEUED ||
           reply.stage==PAL_POST_SENT)) {
        now=time(NULL);
        if(start==(time_t)-1 || now<start || difftime(now,start)>=10.0) break;
        if(reply.stage!=PAL_POST_WAIT_TIMER) {
            memset(&r,0,sizeof(r)); r.x.ax=0x1680; int86(0x2f,&r,&r);
        }
        matched=request(PAL_POST_STATUS,&reply);
    }
    if(!matched) result="NO V0320 PROBE REPLY";
    else if(!ticket || reply.ticket!=ticket) result="REFUSED OR TICKET LOST";
    else if(reply.stage==PAL_POST_DONE &&
            (reply.detail&~4u)==(PAL_PAIR_SHORT|PAL_PAIR_LONG)) {
        result="PASS: 5 MS BEFORE 40 MS AND DISPLAY EVENT ACKNOWLEDGED";
        passed=1;
    } else if(reply.stage==PAL_POST_WAIT_TIMER) result="TIMEOUT: DOS VM TIMER PENDING";
    else if(reply.stage==PAL_POST_QUEUED) result="TIMEOUT: SYSTEM VM EVENT PENDING";
    else if(reply.stage==PAL_POST_SENT) result="TIMEOUT: SHELL COMPLETION PENDING";
    else result="FAIL: TIMER ORDER OR DISPLAY DELIVERY";
    puts(result);
    fprintf(f,"PALDISP v0320\nTicket=%lu Stage=%u ShortFirst=%u LongAfter=%u\n%s\n",
            ticket,reply.stage,!!(reply.detail&PAL_PAIR_SHORT),
            !!(reply.detail&PAL_PAIR_LONG),result);
    if(fclose(f)!=0) { puts("Cannot finish report"); return 2; }
    return passed?0:1;
}
