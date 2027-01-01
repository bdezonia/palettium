/* SPDX-License-Identifier: Apache-2.0 */
#include <dos.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "../windows/win31/vxd/pal_post_probe.h"
#include "../windows/win31/vxd/pal_vm_events.h"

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

static int page_checks(FILE *f)
{
    union REGS r;
    int passed=0;
    const char *result="NO V0328 PROBE REPLY";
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
    return r.x.ax==PAL_POST_REPLY && r.x.bx==PAL_BDA_VERSION;
}


static int bda_report(const char *path)
{
    FILE *f=fopen(path,"w");
    int ok;
    if(!f) { puts("Cannot create report"); return 2; }
    fputs("PALDISP v0334 /BDA\n",f);
    ok=page_checks(f);
    if(fclose(f)) return 2;
    return ok?0:1;
}

static int timer_checks(FILE *f)
{
    union REGS r;
    Reply reply;
    unsigned long ticket;
    int matched,passed=0;
    time_t start,now;
    const char *result;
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
    return passed;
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

static unsigned word_at(const unsigned char *b)
{
    return (unsigned)b[0]|((unsigned)b[1]<<8);
}

static void local_snapshot(unsigned char *b)
{
    unsigned i;
    for(i=0;i<PAL_BYTES;++i) {
        volatile unsigned char __far *src=MK_FP(0x40,PAL_OFFSET(i)-0x400u);
        b[i]=*src;
    }
}

static int snapshot(unsigned op,unsigned char *b)
{
    unsigned i;
    for(i=0;i<PAL_BLOCKS;++i)
        if(!read_high(op+16u*i,b+7u*i)) return 0;
    return 1;
}

static void describe(FILE *f,const char *name,const unsigned char *b)
{
    const unsigned char *l=b+7;
    unsigned i;
    int shape=l[0]==3 && word_at(l+1)==80 && word_at(l+3)==4096 &&
              !word_at(l+5) && !l[25] && word_at(l+26)==0x3d4 &&
              b[0]==24 && word_at(b+1)==16;
    report_high(f,name,b);
    fprintf(f,"  0449-0466");
    for(i=0;i<30;++i) fprintf(f," %02X",(unsigned)l[i]);
    fprintf(f,"\n  mode=%u columns=%u pageBytes=%u start=%04X page=%u CRT=%04X cursor7=%04X\n",
            (unsigned)l[0],word_at(l+1),word_at(l+3),word_at(l+5),
            (unsigned)l[25],word_at(l+26),word_at(l+21));
    fprintf(f,"  equipment=%04X savePointer=%04X:%04X seedShape=%s\n",
            word_at(b+41),word_at(b+39),word_at(b+37),shape?"MATCH":"DIFFERENT");
}

static void differences(FILE *f,const char *label,const unsigned char *a,
                        const unsigned char *b)
{
    unsigned i,n=0;
    fprintf(f,"%s",label);
    for(i=0;i<PAL_BYTES;++i)
        if(a[i]!=b[i]) {
            fprintf(f," %04X=%02X->%02X",PAL_OFFSET(i),(unsigned)a[i],(unsigned)b[i]);
            ++n;
        }
    fprintf(f," (%u changes)\n",n);
}

static void owner_report(FILE *f,const char *name,unsigned sample)
{
    fprintf(f,"A inactive at B %s [%02X] %s %s\n",name,sample,
            page_result(sample&15u),sample==0x74u?"expected pattern":"CHECK");
}

static int trace_request(unsigned op,union REGS *r)
{
    memset(r,0,sizeof(*r));
    r->x.ax=PAL_POST_AX; r->x.bx=PAL_POST_BX; r->x.cx=PAL_POST_CX;
    r->x.dx=PAL_POST_DX; r->x.si=PAL_TRACE_VERSION; r->x.di=op;
    int86(0x2f,r,r);
    return r->x.ax==PAL_POST_REPLY && r->x.bx==PAL_TRACE_VERSION && r->x.si==1;
}

static const char *trace_name(unsigned msg)
{
    switch(msg) {
    case 0: return "DOS_report";
    case PAL_VM_SYS_VM_INIT: return "Sys_VM_Init";
    case PAL_VM_CREATE: return "Create_VM";
    case PAL_VM_CRITICAL_INIT: return "VM_Critical_Init";
    case PAL_VM_INIT: return "VM_Init";
    case PAL_VM_TERMINATE: return "VM_Terminate";
    case PAL_VM_NOT_EXECUTABLE: return "VM_Not_Executable";
    case PAL_VM_DESTROY: return "Destroy_VM";
    case PAL_VM_SUSPEND: return "VM_Suspend";
    case PAL_VM_RESUME: return "VM_Resume";
    default: return "Unknown";
    }
}

static int trace_report(void)
{
    union REGS r;
    unsigned n,i,total,drop,live=0,ended=0,reuse=0,checks=0,skips=0;
    unsigned suspend=0,resume=0,seen[PAL_TRACE_VMS],complete=0,report=0;
    int err;
    const char *result;
    FILE *f=fopen("A:\\PALDISP.TXT","w");
    if(!f) { puts("Cannot create A:\\PALDISP.TXT"); return 2; }
    fputs("PALDISP v0337 VM lifecycle\n",f);
    if(!trace_request(PAL_TRACE_BEGIN,&r) || r.x.cx>PAL_TRACE_ROWS ||
       r.x.di>PAL_TRACE_VMS) {
        result="No v0337 trace. Check PALDISP.386 and Enhanced mode.";
        puts(result); fprintf(f,"%s\n",result); fclose(f); return 2;
    }
    n=r.x.cx; drop=r.x.dx; total=r.x.di;
    memset(seen,0,sizeof(seen));
    fprintf(f,"Events=%u lifetimes=%u dropped=%u\n",n,total,drop);
    fputs("Guest mask bit 0 = G1. Count includes system VM.\n",f);
    for(i=0;i<n;++i) {
        unsigned m,d,id,msg,bit,count,valid,exact,j,expected=1;
        const char *current;
        if(!trace_request(PAL_TRACE_ROW+i,&r) || r.x.di!=i) {
            fprintf(f,"%02u missing reply\n",i); ++skips; continue;
        }
        m=r.x.cx; d=r.x.dx; id=(m>>4)&15u; msg=m&15u;
        if(id>total) { ++skips; continue; }
        bit=id?1u<<(id-1):0;
        if(msg==PAL_VM_CREATE) live|=bit;
        if(msg==PAL_VM_SUSPEND) ++suspend;
        if(msg==PAL_VM_RESUME) ++resume;
        if(msg==0) report=1;
        if(m&PAL_TRACE_REUSE) ++reuse;
        if(id) seen[id-1]|=1u<<msg;
        current=(m&PAL_TRACE_OTHER)==PAL_TRACE_SYSTEM?"system":
                (m&PAL_TRACE_OTHER)==PAL_TRACE_TARGET?"target":
                (m&PAL_TRACE_OTHER)==PAL_TRACE_OTHER?"other":"unknown";
        count=(d>>8)&31u;
        for(j=live;j;j>>=1) expected+=j&1u;
        valid=(m&PAL_TRACE_CLOSED) && !(m&(PAL_TRACE_NESTED|PAL_TRACE_CHANGED));
        exact=valid && count==expected && (d&255u)==live &&
              (d&PAL_TRACE_MEMBER) && (d&PAL_TRACE_CURRENT) &&
              !(d&PAL_TRACE_UNKNOWN) && !(m&(PAL_TRACE_ORPHAN|PAL_TRACE_OVERLAP));
        if(!valid) ++skips;
        else if(!exact) ++checks;
        fprintf(f,"%02u G%u %-17s current=%s count=%u mask=%02X expected=%02X target=%s %s [%04X %04X]",
                i,id,trace_name(msg),current,count,d&255u,live,
                !valid?"?":(d&PAL_TRACE_MEMBER)?"in":"out",
                !valid?"UNSAMPLED":exact?"MATCH":"DIFF",m,d);
        if(m&PAL_TRACE_REUSE) fputs(" HANDLE_REUSED",f);
        if(m&PAL_TRACE_ORPHAN) fputs(" UNTRACKED",f);
        if(m&PAL_TRACE_OVERLAP) fputs(" OVERLAP",f);
        if(m&PAL_TRACE_NESTED) fputs(" REENTRY",f);
        if(m&PAL_TRACE_CHANGED) fputs(" CURRENT_CHANGED",f);
        if(d&PAL_TRACE_UNKNOWN) fputs(" FOREIGN_VM",f);
        fputc('\n',f);
        if(msg==PAL_VM_DESTROY && id) { live&=~bit; ++ended; }
    }
    for(i=0;i<total;++i) {
        unsigned msg;
        fprintf(f,"G%u",i+1);
        if(seen[i]&(1u<<PAL_VM_DESTROY)) {
            if((seen[i]&0x1f80u)==0x1f80u) ++complete;
            for(msg=PAL_VM_CREATE;msg<=PAL_VM_DESTROY;++msg)
                if(!(seen[i]&(1u<<msg))) fprintf(f," missing=%s",trace_name(msg));
            fputs(" ended\n",f);
        } else fputs(" still open or destroy missing\n",f);
    }
    fprintf(f,"Ended=%u full=%u reuse=%u suspend=%u resume=%u differences=%u unsampled=%u\n",
            ended,complete,reuse,suspend,resume,checks,skips);
    result=drop || skips || complete<2 || !report?"PARTIAL":checks?"DIFFERENCES":"COMPLETE";
    fprintf(f,"%s\n",result);
    err=ferror(f);
    if(fclose(f) || err) { puts("Report write failed"); return 2; }
    printf("%s - send A:\\PALDISP.TXT\n",result);
    return drop || skips || complete<2 || !report || checks?1:0;
}

static int creation_report(void)
{
    volatile unsigned short __far *cursor=MK_FP(0x40,0x5e);
    unsigned char before[49],critical[49],init[49],after[49];
    union REGS r,maps,owner;
    unsigned saved,seen,restored,flags=0,mapbits=0,ownerbits=0;
    int have_critical=0,have_init=0,armed=0,marked=0,key=0,enhanced;
    int timer_ok,query_ok,complete;
    FILE *f=fopen(TURN_PATH,"w");
    if(!f) { puts("Cannot create " TURN_PATH); return 2; }
    puts("PALDISP v0334 - consolidated BIOS checks");
    fputs("PALDISP v0334\n",f);
    memset(&r,0,sizeof(r));
    r.x.ax=0x1600;
    int86(0x2f,&r,&r);
    enhanced=(r.x.ax&0xffu)==3;
    if(!enhanced) {
        fputs("SKIP: requires Windows 3.1 Enhanced mode\n",f);
        fclose(f); puts("Requires Windows 3.1 Enhanced mode."); return 2;
    }
    query_ok=page_checks(f);
    timer_ok=timer_checks(f);
    key=ferror(f);
    if(fclose(f) || key) { puts("Report write failed."); return 2; }
    local_snapshot(before);
    saved=*cursor;
    if(query_ok && before[7]==3 && !before[32] && saved!=PAL_CURSOR_MARK) {
        *cursor=PAL_CURSOR_MARK;
        armed=marked=cursor_call(PAL_CURSOR_ARM,&r)==1;
        if(!marked) *cursor=saved;
    }
    if(!armed) armed=cursor_call(PAL_PASSIVE_ARM,&r)==1;
    key=0;
    if(armed) {
        if(!marked) puts("Cursor test skipped. Continuing read-only.");
        puts("Open ONE more windowed DOS prompt. Leave it open.");
        puts("Return here and press Enter. Esc cancels.");
        fflush(stdout);
        do { key=getch(); } while(key!=13 && key!=27);
        if(key==13) {
            mapbits=cursor_call(PAL_GUEST_MAPS,&maps);
            ownerbits=cursor_call(PAL_OWNER_MAPS,&owner);
            have_critical=snapshot(PAL_HIGH_CRITICAL,critical);
            have_init=snapshot(PAL_HIGH_INIT,init);
        }
        flags=cursor_call(PAL_CURSOR_END,&r);
    }
    seen=*cursor;
    if(marked) *cursor=saved;
    restored=*cursor;
    local_snapshot(after);
    f=fopen(TURN_PATH,"a");
    if(!f) { puts("Cannot append to " TURN_PATH); return 2; }
    fprintf(f,"A pageQuery=%d timerPair=%d armed=%d marked=%d flags=%04X\n",
            query_ok,timer_ok,armed,marked,flags);
    if(!armed) fputs("SKIP: startup tracking unavailable. Check v0334 driver and fresh window.\n",f);
    if(key==27) fputs("CANCELED\n",f);
    describe(f,"A before",before);
    describe(f,"A after",after);
    differences(f,"A before to after",before,after);
    fprintf(f,"A saved=%04X seen=%04X restored=%04X\n",saved,seen,restored);
    if(flags&8u) fprintf(f,"A VxD return=%04X\n",r.x.di);
    if((mapbits&0x100u) && (flags&1u)) {
        report_stage(f,"B VM_Critical_Init",maps.x.cx,(mapbits>>4)&15u);
        report_stage(f,"B VM_Init",maps.x.dx,mapbits&15u);
    } else fputs("B mapping samples unavailable\n",f);
    if((ownerbits&0x100u) && (flags&1u)) {
        owner_report(f,"critical",owner.x.cx);
        owner_report(f,"init",owner.x.dx);
    } else fputs("Inactive A samples unavailable\n",f);
    have_critical=have_critical && (flags&2u);
    have_init=have_init && (flags&4u);
    if(have_critical) {
        describe(f,"B critical",critical);
        differences(f,"A before to B critical",before,critical);
    } else fputs("SKIP: no complete B critical snapshot\n",f);
    if(have_init) describe(f,"B init",init);
    else fputs("SKIP: no complete B init snapshot\n",f);
    if(have_critical && have_init) {
        differences(f,"B critical to init",critical,init);
        fprintf(f,"Second range %s across B startup. A return %s.\n",
                memcmp(critical,init,7)?"changed":"stable",
                memcmp(before,after,7)?"changed":"stable");
    }
    complete=have_critical && have_init && flags==15u && marked && timer_ok &&
             query_ok && mapbits && ownerbits;
    if(!marked) fputs("SKIP: marker unavailable\n",f);
    else if(seen!=PAL_CURSOR_MARK || restored!=saved || ((flags&8u) && r.x.di!=seen)) {
        fputs("WARNING: A marker or restore mismatch\n",f); complete=0;
    } else if(have_critical && have_init) {
        fprintf(f,"B VM_Critical_Init=%04X VM_Init=%04X\n",r.x.cx,r.x.dx);
        fputs(r.x.cx==PAL_CURSOR_MARK || r.x.dx==PAL_CURSOR_MARK?
              "OBSERVED: marker present during startup\n":"OBSERVED: marker absent at both startup stages\n",f);
    }
    key=ferror(f);
    if(fclose(f) || key) { puts("Report write failed."); return 2; }
    puts(complete?"COMPLETE: see " TURN_PATH:"PARTIAL: see " TURN_PATH);
    return complete?0:1;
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
    FILE *f;
    int passed;
#ifdef PAL_CAPTURE
    extern int pal_snapshot(int);
    extern int pal_spin(int);
    if(argc==2 && !stricmp(argv[1],"/AUTO")) return pal_snapshot(5);
    if(argc==2 && !stricmp(argv[1],"/TICK")) return pal_snapshot(4);
    if(argc==2 && !stricmp(argv[1],"/COMPUTE")) return pal_spin(1);
    if(argc==2 && !stricmp(argv[1],"/SPIN")) return pal_spin(0);
    if(argc==2 && !stricmp(argv[1],"/BUSY")) return pal_snapshot(3);
    if(argc==2 && !stricmp(argv[1],"/WATCH")) return pal_snapshot(2);
    if(argc==2 && !stricmp(argv[1],"/LIVE")) return pal_snapshot(1);
    if(argc==2 && !stricmp(argv[1],"/SNAP")) return pal_snapshot(0);
#endif
#if defined(__WATCOMC__) || defined(PAL_SWITCH_MODEL)
    if(argc==2 && (!strcmp(argv[1],"/LIFE") || !strcmp(argv[1],"/life"))) return trace_report();
    if(argc==2 && (!strcmp(argv[1],"/ALL") || !strcmp(argv[1],"/all") || !strcmp(argv[1],"/NEW") || !strcmp(argv[1],"/new"))) return creation_report();
    if(argc==2 && (!strcmp(argv[1],"/A") || !strcmp(argv[1],"/a"))) return switch_report(0);
    if(argc==2 && (!strcmp(argv[1],"/B") || !strcmp(argv[1],"/b"))) return switch_report(1);
#endif
    if((argc==2 || argc==3) && (!strcmp(argv[1],"/BDA") || !strcmp(argv[1],"/bda")))
        return bda_report(argc==3?argv[2]:"PALDISP.TXT");
    if(argc>2) { puts("Usage: PALDISP [/BDA] [report-path] or PALDISP /A /B /ALL /LIFE (choose one)"); return 2; }
    f=fopen(argc==2?argv[1]:"PALDISP.TXT","w");
    if(!f) { puts("Cannot create report"); return 2; }
    passed=timer_checks(f);
    if(fclose(f)) return 2;
    return passed?0:1;
}
