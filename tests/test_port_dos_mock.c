/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <dos.h>
#include "../windows/win31/vxd/pal_port_protocol.h"
static unsigned reads,queries;
/* These tests never use the actual hardware port. */
int inp(unsigned port)
{
    const char *mode=getenv("PAL_PORT_MOCK");
    assert(port==PAL_P_PORT && queries==1);
    assert(strcmp(mode,"refuse") && strcmp(mode,"wrong") && strcmp(mode,"dos"));
    ++reads;
    if(!strcmp(mode,"miss")) return 255;
    return PAL_P_VALUE(1u,reads);
}
int int86(int number,union REGS *in,union REGS *out)
{
    const char *mode=getenv("PAL_PORT_MOCK");
    assert(number==0x2f);
    if(in->x.ax==0x1600) { out->x.ax=!strcmp(mode,"dos")?0:0x0a03; return 0; }
    assert(in->x.ax==PAL_P_AX && in->x.bx==PAL_P_BX && in->x.cx==PAL_P_CX &&
           in->x.dx==PAL_P_DX && in->x.si==PAL_P_VERSION && in->x.di==PAL_P_DI);
    ++queries;
    out->x.ax=PAL_P_REPLY; out->x.bx=!strcmp(mode,"wrong")?0:PAL_P_VERSION;
    out->x.cx=!strcmp(mode,"refuse")?PAL_P_SYSTEM|PAL_P_READY:PAL_P_OK;
    out->x.dx=1; out->x.si=!strcmp(mode,"counter")?0:(unsigned short)reads; out->x.di=0;
    return 0;
}
