/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <dos.h>
#include "../windows/win31/vxd/pal_ret_protocol.h"
static unsigned queries,runs;
static unsigned char page[4096];
void *mock_dos_fp(unsigned seg,unsigned offset)
{
    assert(seg==PAL_R_SEG && !offset && runs>=2);
    return page;
}
unsigned long pal_ret_run(void)
{
    const char *m=getenv("PAL_RET_MOCK");
    if(runs) {
        assert((runs==1 && queries==21) || (runs==2 && queries==22));
        page[PAL_R_OFFSET]=0x5a;
        if(runs==2 && !strcmp(m,"lost")) page[4095]^=1;
        ++runs; return 0x12365a7bUL;
    }
    assert(queries==6 && !runs && strcmp(m,"refused") && strcmp(m,"wrong") && strcmp(m,"dos"));
    ++runs;
    return !strcmp(m,"badreg")?0x1236127bUL:0x12365a7bUL;
}
int int86(int number,union REGS *in,union REGS *out)
{
    const char *m=getenv("PAL_RET_MOCK");
    unsigned cmd=in->x.dx;
    assert(number==0x2f);
    if(in->x.ax==0x1600) { out->x.ax=!strcmp(m,"dos")?0:0x0a03; return 0; }
    assert(in->x.ax==PAL_R_AX && in->x.bx==PAL_R_BX && in->x.cx==PAL_R_CX &&
           in->x.si==PAL_R_VERSION && in->x.di==PAL_R_DI);
    ++queries;
    out->x.ax=PAL_R_REPLY; out->x.bx=!strcmp(m,"wrong")?0:PAL_R_VERSION;
    if(cmd==PAL_R_END) {
        assert(queries==1);
        out->x.cx=PAL_R_DONE; out->x.dx=2; out->x.si=4;
        out->x.di=!strcmp(m,"retained")?2:3;
    } else if(queries==21) {
        assert(cmd==PAL_R_DIRECT && runs==1);
        out->x.cx=PAL_R_WAIT; out->x.dx=0; out->x.si=2;
    } else if(queries==22 || queries==23) {
        assert(cmd==PAL_R_CHECK && runs==queries-20);
        out->x.cx=runs==2?PAL_R_WAIT:PAL_R_DONE;
        out->x.dx=runs-1; out->x.si=runs+1; out->x.di=0;
    } else if(queries==1) {
        assert(cmd==PAL_R_QUERY && !runs);
        out->x.cx=(!strcmp(m,"refused") || !strcmp(m,"alloc"))?PAL_R_UNAVAILABLE:PAL_R_READY;
    } else if(queries==2) {
        assert(cmd==PAL_R_DIAG && !runs);
        out->x.cx=!strcmp(m,"refused")?PAL_R_PF_GLOBAL_CLAIM:PAL_R_PF_OK;
        out->x.dx=!strcmp(m,"refused")?0x47f:0x1fff;
        out->x.si=1; out->x.di=0xd;
    } else if(queries==3) {
        assert(cmd==PAL_R_CLAIMS && !runs);
        out->x.cx=0; out->x.dx=1;
        out->x.si=0; out->x.di=1;
    } else if(queries==4) {
        assert(cmd==PAL_R_EARLY && !runs);
        out->x.cx=0; out->x.dx=!strcmp(m,"refused")?1:0;
        out->x.si=0; out->x.di=!strcmp(m,"refused")?0:1;
    } else if(queries==5) {
        assert(cmd==PAL_R_AINFO && !runs);
        out->x.cx=!strcmp(m,"refused")?PAL_R_AL_PENDING:
            (!strcmp(m,"alloc")?PAL_R_AL_PTE_ACCESS:PAL_R_AL_OK);
        out->x.dx=!strcmp(m,"refused")?0:1;
        out->x.si=!strcmp(m,"alloc")?5:7; out->x.di=0x1a;
    } else if(queries==6) {
        assert(cmd==PAL_R_AADDR && !runs);
        out->x.cx=0; out->x.dx=0x60; out->x.si=0; out->x.di=0x60;
    } else if(queries==7) {
        assert(cmd==PAL_R_FINISH && runs==1);
        out->x.cx=PAL_R_PASS; out->x.dx=0x0200;
        out->x.si=3; out->x.di=!strcmp(m,"duplicate")?0x0303:0x0203;
    } else if(queries==8) {
        assert(cmd==PAL_R_FLAGS && runs==1);
        out->x.cx=0x0202; out->x.dx=3; out->x.si=0x0202; out->x.di=3;
    } else if(queries==9) {
        assert(cmd==PAL_R_CINFO && runs==1);
        out->x.cx=PAL_R_CL_OK; out->x.dx=PAL_R_AS_ARMED;
        out->x.si=0; out->x.di=0x50;
    } else if(queries==10) {
        assert(cmd==PAL_R_CADDR && runs==1);
        out->x.cx=0; out->x.dx=0x50; out->x.si=0; out->x.di=0x20;
    } else if(queries==11) {
        assert(cmd==PAL_R_CPTE && runs==1);
        out->x.cx=0xa007; out->x.dx=0xf; out->x.si=0xa007; out->x.di=0xf;
    } else if(queries==12) {
        assert(queries==12 && cmd==PAL_R_CCODE && runs==1);
        out->x.cx=0x100; out->x.dx=2; out->x.si=0xd000; out->x.di=0x2c;
    } else {
        assert(queries<=20 && cmd==PAL_R_CONTEXT+queries-13 && runs==1);
        if(cmd&1u) {
            out->x.cx=out->x.dx=0;
            out->x.si=!strcmp(m,"debug") && queries==16;
            out->x.di=1;
        } else {
            out->x.cx=1; out->x.dx=0x4321;
            out->x.si=queries==13?0xffff:0;
            out->x.di=queries==13?0xffff:0;
        }
    }
    return 0;
}
