/* SPDX-License-Identifier: Apache-2.0 */
#include <dos.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "../windows/win31/vxd/palquery.h"
int int86(int n,union REGS *in,union REGS *out)
{
    const char *mode=getenv("PAL_Q_MOCK");
    PAL_Query q;
    PAL_QueryFrame f;
    assert(n==0x2f && mode);
    if(in->x.ax==0x1600) {
        out->x.ax=!strcmp(mode,"outside")?0:0x0a03;
        return 0;
    }
    assert(strcmp(mode,"outside"));
    assert(in->x.ax==PAL_Q_AX && in->x.bx==PAL_Q_BX &&
           in->x.cx==PAL_Q_CX && in->x.dx==PAL_Q_DX &&
           in->x.si==PAL_Q_SI && in->x.di==PAL_Q_DI);
    if(!strcmp(mode,"missing")) return 0;
    memset(&q,0,sizeof(q));
    memset(&f,0,sizeof(f));
    f.eax=in->x.ax; f.ebx=in->x.bx; f.ecx=in->x.cx;
    f.edx=in->x.dx; f.esi=in->x.si; f.edi=in->x.di;
    assert(pal_query_control(&q,1,1,1)==PAL_Q_INSTALL);
    if(strcmp(mode,"incomplete")) {
        pal_query_control(&q,2,0,0); pal_query_control(&q,3,1,0);
        pal_query_control(&q,7,2,0); pal_query_control(&q,8,2,0);
        pal_query_control(&q,9,2,0);
    }
    assert(pal_query_reply(&q,strcmp(mode,"other")?2:3,&f));
    out->x.ax=(unsigned short)f.eax; out->x.bx=(unsigned short)f.ebx;
    out->x.cx=(unsigned short)f.ecx; out->x.dx=(unsigned short)f.edx;
    out->x.si=(unsigned short)f.esi; out->x.di=(unsigned short)f.edi;
    if(!strcmp(mode,"bad")) out->x.dx=255;
    return 0;
}
