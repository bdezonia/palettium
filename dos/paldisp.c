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

static int report_stage(FILE *f,const char *name,unsigned sample)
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
    if(!mapped(sys) || guest!=PAL_PAGE_RW || !mapped(low) ||
       (sample&(PAL_CONTEXT_CHANGED|PAL_SAME_HIGH))) return 0;
    if(sample&PAL_CURRENT_GUEST) return (sample&PAL_LOW_GUEST) && low==guest;
    return (sample&PAL_CURRENT_SYSTEM) && (sample&PAL_LOW_SYSTEM) && low==sys;
}

static const char *reference_status(unsigned code)
{
    switch(code) {
    case PAL_REF_NONE: return "no sample";
    case PAL_REF_OK: return "verified";
    case PAL_REF_CONTEXT: return "system VM not current or reentry";
    case PAL_REF_ALIAS: return "invalid system alias";
    case PAL_REF_LOCK_FAILED: return "lock failed";
    case PAL_REF_SETUP_FAILED: return "initial system/low mismatch or unavailable";
    case PAL_REF_UNAVAILABLE: return "live mapping unavailable";
    case PAL_REF_CHANGED: return "system mapping changed";
    case PAL_REF_UNLOCK_FAILED: return "unlock failed";
    default: return "unknown";
    }
}

static int bda_report(const char *path)
{
    union REGS r;
    FILE *f;
    int passed=0;
    const char *result="NO V0327 PROBE REPLY";
    f=fopen(path,"w");
    if(!f) { puts("Cannot create report"); return 2; }
    puts("PALDISP v0327 - DOS BIOS page isolation");
    fputs("PALDISP v0327\n",f);
    memset(&r,0,sizeof(r));
    r.x.ax=PAL_POST_AX; r.x.bx=PAL_POST_BX; r.x.cx=PAL_POST_CX;
    r.x.dx=PAL_POST_DX; r.x.si=PAL_BDA_VERSION; r.x.di=PAL_BDA_QUERY;
    int86(0x2f,&r,&r);
    if(r.x.ax==PAL_POST_REPLY && r.x.bx==PAL_BDA_VERSION) {
        unsigned refs=r.x.si;
        fprintf(f,"System reference [%04X] %s\n",refs,reference_status(refs>>12));
        fprintf(f,"  Critical=%s Init=%s DOS=%s\n",
                reference_status((refs>>8)&15u),reference_status((refs>>4)&15u),
                reference_status(refs&15u));
        passed=refs==0x1111u;
        passed&=report_stage(f,"VM_Critical_Init",r.x.cx);
        passed&=report_stage(f,"VM_Init",r.x.dx);
        passed&=report_stage(f,"DOS",r.x.di);
        if(!(r.x.di&PAL_CURRENT_GUEST)) passed=0;
        result=passed?"PASS: LOCKED SYSTEM PAGE AND DISTINCT GUEST BIOS PAGE":
                      "OBSERVED: SEE BIOS PAGE REPORT";
    }
    puts(result);
    fprintf(f,"%s\n",result);
    if(fclose(f)!=0) { puts("Cannot finish report"); return 2; }
    return passed?0:1;
}

int main(int argc,char **argv)
{
    union REGS r;
    Reply reply;
    unsigned long ticket;
    int matched,passed=0;
    time_t start,now;
    FILE *f;
    const char *result;
    if((argc==2 || argc==3) && (!strcmp(argv[1],"/BDA") || !strcmp(argv[1],"/bda")))
        return bda_report(argc==3?argv[2]:"PAL327.TXT");
    if(argc>2) { puts("Usage: PALDISP [/BDA] [report-path]"); return 2; }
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
