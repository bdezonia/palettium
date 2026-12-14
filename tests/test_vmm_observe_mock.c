/* SPDX-License-Identifier: Apache-2.0 */
#include <dos.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "pal_observe_query.h"

int int86(int n,union REGS *in,union REGS *out)
{
    static PAL_ObserveQuery q;
    static unsigned initialized,reads;
    const char *m=getenv("PAL_OBS_MOCK");
    PAL_QueryFrame f;
    unsigned bank;
    assert(n==0x2f && m);
    if(in->x.ax==0x1600) {
        out->x.ax=!strcmp(m,"outside")?0:0x0a03;
        return 0;
    }
    assert(strcmp(m,"outside") && in->x.di>=PAL_O_BANK &&
           in->x.di<PAL_O_BANK+PAL_O_BANKS);
    bank=in->x.di-PAL_O_BANK;
    if(!strcmp(m,"missing") || (!strcmp(m,"partial") && bank==3)) return 0;
    if(!initialized) {
        initialized=1;
        assert(pal_observe_query_control(&q,1,1,1)==PAL_Q_INSTALL);
        pal_observe_query_control(&q,2,0,0);
        pal_observe_query_control(&q,3,1,0);
        pal_observe_query_control(&q,7,2,0);
        if(!strcmp(m,"notes") || !strcmp(m,"noteerror") || !strcmp(m,"badnote") || !strcmp(m,"badreason"))
            pal_observe_query_control(&q,13,2,0);
        pal_observe_query_control(&q,8,2,0);
        if(!strcmp(m,"notes") || !strcmp(m,"noteerror") || !strcmp(m,"badnote") || !strcmp(m,"badreason"))
            pal_observe_query_control(&q,14,2,0);
        pal_observe_query_control(&q,9,2,0);
        pal_observe_query_control(&q,7,3,0);
        pal_observe_query_control(&q,8,3,0);
        pal_observe_query_control(&q,9,3,0);
        if(!strcmp(m,"noteerror"))
            pal_observe_query_control(&q,9,3,0);
        pal_observe_query_control(&q,10,2,0);
        if(!strcmp(m,"notes") || !strcmp(m,"noteerror") || !strcmp(m,"badnote") || !strcmp(m,"badreason"))
            pal_observe_query_control(&q,13,2,0);
        pal_observe_query_control(&q,11,2,0);
        pal_observe_query_control(&q,12,2,0);
    }
    memset(&f,0,sizeof(f));
    f.eax=in->x.ax; f.ebx=in->x.bx; f.ecx=in->x.cx;
    f.edx=in->x.dx; f.esi=in->x.si; f.edi=in->x.di;
    assert(pal_observe_query_reply(&q,strcmp(m,"other")?3:4,&f));
    out->x.ax=(unsigned short)f.eax; out->x.bx=(unsigned short)f.ebx;
    out->x.cx=(unsigned short)f.ecx; out->x.dx=(unsigned short)f.edx;
    out->x.si=(unsigned short)f.esi; out->x.di=(unsigned short)f.edi;
    if(bank==0) ++reads;
    if(bank==1 && (!strcmp(m,"unstable") || (!strcmp(m,"retry") && reads==1)))
        ++out->x.cx;
    if(!strcmp(m,"bad") && bank==2) out->x.di=99;
    if(!strcmp(m,"overflow") && bank==0) out->x.dx|=PAL_O_OVERFLOW;
    if(!strcmp(m,"badnote") && bank==8) out->x.dx|=0x8000u;
    if(!strcmp(m,"badreason") && bank==8)
        out->x.dx=(out->x.dx&~0x3000u)|(PAL_O_NOTE_REFUSED<<PAL_O_NOTE_REASON_SHIFT);
    return 0;
}
