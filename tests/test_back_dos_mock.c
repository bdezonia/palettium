/* SPDX-License-Identifier: Apache-2.0 */
#include <dos.h>
#include <stdlib.h>
#include <string.h>
#include "../windows/win31/vxd/pal_back_protocol.h"
int int86(int number,union REGS *in,union REGS *out)
{
    const char *mode=getenv("PAL_BACK_MOCK");
    static const unsigned data[PAL_B_BANKS][3]={
        {15,3,3},{2,2,1},{3,1,0},{2,1,1},{3,0,3},{0,0,0},{0,0,9},{3,0,0}
    };
    unsigned n;
    (void)number;
    if(in->x.ax==0x1600) { out->x.ax=0x0a03; return 0; }
    if(in->x.ax!=PAL_B_AX || in->x.bx!=PAL_B_BX || in->x.cx!=PAL_B_CX ||
       in->x.dx!=PAL_B_DX || in->x.si!=PAL_B_VERSION ||
       in->x.di<PAL_B_BANK || in->x.di>=PAL_B_BANK+PAL_B_BANKS) abort();
    n=in->x.di-PAL_B_BANK;
    out->x.ax=PAL_B_REPLY; out->x.bx=PAL_B_VERSION; out->x.cx=20;
    out->x.dx=data[n][0]; out->x.si=data[n][1]; out->x.di=data[n][2];
    if(mode && !strcmp(mode,"pending") && n==2) out->x.di=1;
    if(mode && !strcmp(mode,"one") && n==0) out->x.di=2;
    if(mode && !strcmp(mode,"epoch") && n==3) out->x.cx=21;
    return 0;
}
