/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <dos.h>
#include "../windows/win31/vxd/pal_map_protocol.h"
static unsigned queries, access;
static unsigned char data[PAL_M_BYTES];
void *mock_dos_fp(unsigned seg,unsigned ofs)
{
    const char *m=getenv("PAL_MAP_MOCK");
    unsigned i;
    assert(queries==1 && !access && seg==0x2200 && !ofs);
    assert(!strcmp(m,"pass") || !strcmp(m,"miss") || !strcmp(m,"changed"));
    ++access;
    for(i=0;i<PAL_M_BYTES;++i) data[i]=(unsigned char)PAL_M_VALUE(2,i);
    if(!strcmp(m,"miss")) data[4095]^=1;
    return data;
}
int int86(int number,union REGS *in,union REGS *out)
{
    const char *m=getenv("PAL_MAP_MOCK");
    assert(number==0x2f);
    if(in->x.ax==0x1600) { out->x.ax=!strcmp(m,"dos")?0:0x0a03; return 0; }
    assert(in->x.ax==PAL_M_AX && in->x.bx==PAL_M_BX && in->x.cx==PAL_M_CX &&
           in->x.dx==PAL_M_DX && in->x.si==PAL_M_VERSION && in->x.di==PAL_M_DI);
    ++queries;
    if(queries==2) assert(access==1);
    out->x.ax=PAL_M_REPLY;
    out->x.bx=!strcmp(m,"wrong")?0:PAL_M_VERSION;
    out->x.cx=!strcmp(m,"refuse")?PAL_M_RESERVED|PAL_M_FAULT:PAL_M_OK;
    out->x.dx=2;
    out->x.si=!strcmp(m,"vga")?0xa000:!strcmp(m,"unaligned")?0x2201:0x2200;
    out->x.di=!strcmp(m,"changed") && queries==2?0:0x101;
    return 0;
}
