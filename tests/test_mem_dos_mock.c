/* SPDX-License-Identifier: Apache-2.0 */
#include <dos.h>
#include <stdlib.h>
#include <string.h>
#include "../windows/win31/vxd/pal_mem_protocol.h"
int int86(int number,union REGS *in,union REGS *out)
{
    unsigned n;
    const char *mode=getenv("PAL_MEM_MOCK");
    static const unsigned data[5][3]={{2,15,1},{2,2,0},{64,256,0},{0,0,0},{0,20,0}};
    (void)number;
    if(in->x.ax==0x1600) { out->x.ax=0x0a03; return 0; }
    if(in->x.ax!=PAL_M_AX || in->x.bx!=PAL_M_BX || in->x.cx!=PAL_M_CX ||
       in->x.dx!=PAL_M_DX || in->x.si!=PAL_M_VERSION || in->x.di<PAL_M_BANK ||
       in->x.di>=PAL_M_BANK+PAL_M_BANKS) abort();
    n=in->x.di-PAL_M_BANK;
    out->x.ax=PAL_M_REPLY; out->x.bx=PAL_M_VERSION; out->x.cx=n;
    out->x.dx=data[n][0]; out->x.si=data[n][1]; out->x.di=data[n][2];
    if(mode && !strcmp(mode,"fail") && n==1) { out->x.si=1; out->x.di=1; }
    if(mode && !strcmp(mode,"wrong") && n==0) out->x.bx=0x0236;
    return 0;
}
