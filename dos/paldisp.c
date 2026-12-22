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
    case PAL_BDA_MISSING: return "no matching guest event";
    case PAL_BDA_PRIVATE: return "private and writable";
    case PAL_BDA_REENTRY: return "VMM reentry";
    case PAL_BDA_BAD_HIGH: return "invalid high alias";
    case PAL_BDA_PTE_FAILED: return "page query failed";
    case PAL_BDA_ABSENT: return "page absent";
    case PAL_BDA_READ_ONLY: return "guest page read-only";
    case PAL_BDA_SHARED: return "shared with system";
    case PAL_BDA_CHANGED: return "mapping changed during sample";
    default: return "unknown reply";
    }
}

static int bda_report(const char *path)
{
    union REGS r;
    FILE *f;
    int passed=0;
    const char *result="NO V0324 PROBE REPLY";
    f=fopen(path,"w");
    if(!f) { puts("Cannot create report"); return 2; }
    puts("PALDISP v0324 - DOS BIOS page isolation");
    fputs("PALDISP v0324\n",f);
    memset(&r,0,sizeof(r));
    r.x.ax=PAL_POST_AX; r.x.bx=PAL_POST_BX; r.x.cx=PAL_POST_CX;
    r.x.dx=PAL_POST_DX; r.x.si=PAL_BDA_VERSION; r.x.di=PAL_BDA_QUERY;
    int86(0x2f,&r,&r);
    if(r.x.ax==PAL_POST_REPLY && r.x.bx==PAL_BDA_VERSION) {
        fprintf(f,"VM_Critical_Init=%u %s\nVM_Init=%u %s\nDOS=%u %s\n",
                r.x.cx,page_result(r.x.cx),r.x.dx,page_result(r.x.dx),
                r.x.di,page_result(r.x.di));
        passed=r.x.cx==PAL_BDA_PRIVATE && r.x.dx==PAL_BDA_PRIVATE &&
               r.x.di==PAL_BDA_PRIVATE;
        result=passed?"PASS: PRIVATE WRITABLE BIOS PAGE AT ALL THREE STAGES":
                      "INCOMPLETE: SEE BIOS PAGE REPORT";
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
        return bda_report(argc==3?argv[2]:"PAL324.TXT");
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
