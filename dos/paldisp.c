/* SPDX-License-Identifier: Apache-2.0 */
#include <dos.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "../windows/win31/vxd/pal_post_probe.h"

typedef struct Reply {
    unsigned stage,fired;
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
    reply->fired=r.x.di;
    return 1;
}

int main(void)
{
    union REGS r;
    Reply reply={PAL_POST_REFUSED,0,0};
    int matched,passed=0;
    unsigned long ticket;
    time_t start,now;
    FILE *f=fopen("PALDISP.TXT","w");
    const char *result;
    if(!f) { puts("Cannot create PALDISP.TXT"); return 2; }
    puts("PALDISP v0317 - DOS VM timer and display test");
    puts("Visible test line: 0123456789 ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    fflush(stdout);
    matched=request(PAL_POST_TIMED,&reply);
    ticket=reply.ticket;
    start=time(NULL);
    while(matched && ticket && reply.ticket==ticket &&
          (reply.stage==PAL_POST_WAIT_TIMER || reply.stage==PAL_POST_QUEUED ||
           reply.stage==PAL_POST_SENT)) {
        now=time(NULL);
        if(start==(time_t)-1 || now<start || difftime(now,start)>=10.0) break;
        /* A pending VM timer counts time spent executing this DOS VM.
         * Yield to the shell after the timer queues its display event. */
        if(reply.stage!=PAL_POST_WAIT_TIMER) {
            memset(&r,0,sizeof(r)); r.x.ax=0x1680; int86(0x2f,&r,&r);
        }
        matched=request(PAL_POST_STATUS,&reply);
    }
    if(!matched) result="NO V0317 PROBE REPLY";
    else if(!ticket || reply.ticket!=ticket) result="REFUSED OR TICKET LOST";
    else if(reply.stage==PAL_POST_DONE && reply.fired==1) {
        result="PASS: VM TIMER FIRED AND DISPLAY EVENT ACKNOWLEDGED";
        passed=1;
    } else if(reply.stage==PAL_POST_WAIT_TIMER) result="TIMEOUT: DOS VM TIMER PENDING";
    else if(reply.stage==PAL_POST_QUEUED) result="TIMEOUT: SYSTEM VM EVENT PENDING";
    else if(reply.stage==PAL_POST_SENT) result="TIMEOUT: SHELL COMPLETION PENDING";
    else result="FAIL: TIMER OR DISPLAY DELIVERY";
    puts(result);
    fprintf(f,"PALDISP v0317\nTicket=%lu Stage=%u TimerFired=%u\n%s\n",
            ticket,reply.stage,reply.fired,result);
    if(fclose(f)!=0) { puts("Cannot finish PALDISP.TXT"); return 2; }
    return passed?0:1;
}
