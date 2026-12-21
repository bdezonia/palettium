/* SPDX-License-Identifier: Apache-2.0 */
#include <dos.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "../windows/win31/vxd/pal_post_probe.h"

static unsigned request(unsigned op,unsigned long *ticket)
{
    union REGS r;
    memset(&r,0,sizeof(r));
    r.x.ax=PAL_POST_AX; r.x.bx=PAL_POST_BX; r.x.cx=PAL_POST_CX;
    r.x.dx=PAL_POST_DX; r.x.si=PAL_POST_VERSION; r.x.di=op;
    int86(0x2f,&r,&r);
    if(r.x.ax!=PAL_POST_REPLY || r.x.bx!=PAL_POST_VERSION) return PAL_POST_REFUSED;
    *ticket=((unsigned long)r.x.si<<16)|r.x.dx;
    return r.x.cx;
}

int main(void)
{
    union REGS r;
    unsigned stage;
    unsigned long ticket=0,observed=0;
    time_t start;
    FILE *f=fopen("PALDISP.TXT","w");
    const char *result;
    if(!f) { puts("Cannot create PALDISP.TXT"); return 2; }
    puts("PALDISP v0316 - Windows DOS window display test");
    puts("Visible test line: 0123456789 ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    fflush(stdout);
    stage=request(PAL_POST_START,&ticket);
    start=time(NULL);
    while(ticket && (stage==PAL_POST_QUEUED || stage==PAL_POST_SENT) &&
          start!=(time_t)-1 && difftime(time(NULL),start)>=0 &&
          difftime(time(NULL),start)<10.0) {
        memset(&r,0,sizeof(r)); r.x.ax=0x1680; int86(0x2f,&r,&r);
        stage=request(PAL_POST_STATUS,&observed);
        if(observed!=ticket) { stage=PAL_POST_REFUSED; break; }
    }
    if(stage==PAL_POST_DONE && ticket) result="PASS: WINDOW DISPLAY EVENT ACKNOWLEDGED";
    else if(stage==PAL_POST_QUEUED) result="TIMEOUT: SYSTEM VM EVENT PENDING";
    else if(stage==PAL_POST_SENT) result="TIMEOUT: SHELL COMPLETION PENDING";
    else if(stage==PAL_POST_FAILED) result="FAIL: DISPLAY EVENT DELIVERY";
    else result="REFUSED: CHECK DEVICE AND WINDOWS DOS BOX";
    printf("%s\n",result);
    fprintf(f,"PALDISP v0316\nTicket=%lu Stage=%u\n%s\n",ticket,stage,result);
    if(fclose(f)!=0) { puts("Cannot finish PALDISP.TXT"); return 2; }
    return stage==PAL_POST_DONE && ticket?0:1;
}
