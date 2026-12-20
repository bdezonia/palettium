/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdio.h>
#include "pal_vdd_lab_trace.h"
#include "pal_vdd_bus.h"

static unsigned idx,reg[5],writes;
void PAL_LIFE_CALL pal_vdd_os_out8(unsigned port,unsigned value)
{
    assert(value<=255u);
    if(port==0x7a) { assert(value==0 || value==1 || value==2 || value==4); idx=value; }
    else { assert(port==0x7b); reg[idx]=value; }
    ++writes;
}
int main(int argc,char **argv)
{
    unsigned old;
    unsigned failure=argc>1?PAL_EXIT_CRIT_RC:PAL_EXIT_RESTORE;
    (void)argv;
    PAL_TRACE_CONTROL(1);
    assert(reg[1]==1 && reg[4]==0x10 && reg[2]==1 && reg[0]==0);
    PAL_TRACE(0x31,0x3c4);
    assert(reg[4]==0x31 && reg[2]==0xc4);
    pal_vdd_lab_layout(0xf8,0x53,0xa7);
    assert(reg[4]==0xf8 && reg[2]==0x53 && reg[1]==0xa7);
    PAL_TRACE_FREEZE(2);
    assert(reg[0]==2);
    old=writes;
    PAL_TRACE_CONTROL(5);
    PAL_TRACE(0x19,5);
    PAL_TRACE_FREEZE(4);
    pal_vdd_lab_layout(0xe0,0xe9,7);
    assert(writes==old && reg[4]==0xf8 && reg[2]==0x53 && reg[1]==0xa7 && reg[0]==2);
    PAL_TRACE_EXIT(0x40u);
    assert(reg[0]==0x42 && reg[4]==0xf8 && reg[2]==0x53 && reg[1]==0xa7);
    PAL_TRACE_EXIT(0x91u);
    assert(reg[0]==0x42);
    PAL_TRACE_EXIT(failure);
    assert(reg[0]==(failure|2u));
    old=writes;
    PAL_TRACE_EXIT(0x80u);
    PAL_TRACE_EXIT(PAL_EXIT_RELEASE);
    PAL_TRACE_EXIT(0x40u);
    assert(writes==old && reg[0]==(failure|2u) && reg[4]==0xf8 && reg[2]==0x53 && reg[1]==0xa7);
    if(argc>1) puts("PASS: outer shutdown control refusal remains sticky across later exit results");
    else puts("PASS: explicit debug-card trace retains first failure and independently reports sticky handback outcome");
    return 0;
}
