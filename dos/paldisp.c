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

/* Issue four non-consuming BIOS status polls before any DOS clock or
 * file I/O. Windows still reflects each one to the normal BIOS path. */
static void poll_keyboard(void)
{
    union REGS r;
    unsigned i;
    for(i=0;i<4u;++i) {
        memset(&r,0,sizeof(r));
        r.h.ah=(i&1u)?0x11:1;
        int86(0x16,&r,&r);
    }
}

int main(int argc,char **argv)
{
    union REGS r;
    Reply reply;
    int matched,passed=0;
    unsigned attempt,polls;
    unsigned long ticket;
    time_t start,now;
    FILE *f;
    const char *result="NO V0318 PROBE REPLY";
    if(argc>2) { puts("Usage: PALDISP [report-path]"); return 2; }
    f=fopen(argc==2?argv[1]:"PALDISP.TXT","w");
    if(!f) { puts("Cannot create report"); return 2; }
    puts("PALDISP v0318 - fourth BIOS status poll and display acknowledgment");
    puts("Visible test line: 0123456789 ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    fflush(stdout);
    fputs("PALDISP v0318\n",f);
    for(attempt=1;attempt<=4;++attempt) {
        reply.ticket=0; reply.stage=PAL_POST_REFUSED; reply.detail=0;
        matched=request(PAL_POST_RACE,&reply);
        ticket=reply.ticket;
        if(matched && ticket && reply.stage==PAL_POST_WAIT_TIMER) poll_keyboard();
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
        polls=reply.detail>>8;
        fprintf(f,"Attempt=%u Ticket=%lu Stage=%u Hook=%u Polls=%u PollWon=%u TimerFired=%u\n",
                attempt,ticket,reply.stage,(reply.detail>>2)&1u,polls,
                (reply.detail>>1)&1u,reply.detail&1u);
        if(!matched) result="NO V0318 PROBE REPLY";
        else if(!(reply.detail&4u)) result="REFUSED: INT 16H HOOK UNAVAILABLE";
        else if(!ticket || reply.ticket!=ticket) result="REFUSED OR TICKET LOST";
        else if(reply.stage==PAL_POST_DONE && reply.detail==0x406u) {
            result="PASS: FOURTH POLL CANCELED TIMER AND DISPLAY EVENT ACKNOWLEDGED";
            passed=1;
        } else if(reply.stage==PAL_POST_DONE && (reply.detail&3u)==1 && polls<4u) {
            result="TIMER WON: FOURTH-POLL PATH UNCONFIRMED";
            continue;
        } else if(reply.stage==PAL_POST_WAIT_TIMER) result="TIMEOUT: DOS VM TIMER PENDING";
        else if(reply.stage==PAL_POST_QUEUED) result="TIMEOUT: SYSTEM VM EVENT PENDING";
        else if(reply.stage==PAL_POST_SENT) result="TIMEOUT: SHELL COMPLETION PENDING";
        else result="FAIL: POLL OR DISPLAY DELIVERY";
        break;
    }
    puts(result);
    fprintf(f,"%s\n",result);
    if(fclose(f)!=0) { puts("Cannot finish report"); return 2; }
    return passed?0:1;
}
