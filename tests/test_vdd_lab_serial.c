/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "pal_vdd_lab_trace.h"
#include "pal_vdd_bus.h"

static unsigned lcr=0x9bu,ier=5u,dll=12u,dlm=1u,status=0x60u;
static unsigned used,polls,fail_after,lsr_delay;
static char output[16384];

unsigned PAL_LIFE_CALL pal_vdd_os_in8(unsigned port)
{
    if(port==0x2fdu) {
        ++polls;
        if(fail_after && used>=fail_after) return 0;
        if(lsr_delay) { --lsr_delay; return 0; }
        return status;
    }
    if(port==0x2fbu) return lcr;
    if(port==0x2f9u) return (lcr&128u)?dlm:ier;
    assert(port==0x2f8u && (lcr&128u)); return dll;
}
void PAL_LIFE_CALL pal_vdd_os_out8(unsigned port,unsigned value)
{
    if(port==0x7au || port==0x7bu) return;
    if(port==0x2fbu) lcr=value;
    else if(port==0x2f9u) { if(lcr&128u) dlm=value; else ier=value; }
    else {
        assert(port==0x2f8u);
        if(lcr&128u) dll=value;
        else {
            assert(lcr==3u && !ier && dll==1 && !dlm && used+1u<sizeof(output));
            output[used++]=(char)value;
            lsr_delay=1;
        }
    }
}
int main(int argc,char **argv)
{
    unsigned i;
    unsigned char seq[5]={3,0,3,0,3},gc[9]={0,0,0,0,0,16,14,0,255};
    if(argc>1) fail_after=6;
    (void)argv;
    pal_vdd_lab_first_block(0x3c5,0,1,3);
    pal_vdd_lab_first_block(0x3c2,0,0xe3,0x67);
    pal_vdd_lab_reset_entry(0x67,0,15,0x80);
    pal_vdd_lab_reset_state(4,1,1);
    pal_vdd_lab_reset_state(0,11,0);
    pal_vdd_lab_reset_entry(0xe3,1,3,0);
    pal_vdd_lab_reset_state(3,0,0);
    for(i=0;i<270u;++i) PAL_TRACE_EVENT('W',0x3d4u,i,1);
    PAL_TRACE_EVENT('W',0x3d5u,0x18,1);
    pal_vdd_lab_first_loss(0x3d5,0x35,0x18,0x08,5);
    for(i=0;i<6u;++i) {
        pal_vdd_lab_first_loss(0x3d5,0x31,0,0x55,1);
        PAL_TRACE_EVENT('R',0x3cc,0x67,0);
    }
    for(i=0;i<256u;++i) PAL_TRACE_EVENT('W',0x3c5,i,0);
    assert(!used && !polls);
    pal_vdd_lab_layout(0xd5,0xd5,0x35);
    pal_vdd_lab_page_registers(0x67,seq,gc,0x01000000UL);
    seq[4]=2;
    pal_vdd_lab_page_registers(0xe3,seq,gc,0);
    pal_vdd_lab_page_failure(0xa0,0x7500,0xd5d535UL);
    PAL_TRACE_FREEZE(2);
    PAL_TRACE_EXIT(0x40);
    pal_vdd_lab_terminal(3,0,4,0);
    assert(lcr==0x9b && ier==5 && dll==12 && dlm==1);
    if(argc>1) {
        assert(used==6 && polls<8300);
        puts("PASS: stalled serial capture stops within its poll bound and restores UART");
    } else {
        assert(strstr(output,"V 0314 02 00000010 00000001\r\nK D5 D5 35 02\r\nD 00A0 7500 D5D535\r\nH 67 03 00 03 00 03 00 00 00 00 00 10 0E 00 FF 01000000\r\nG 03C5 00 01 03\r\nX 03D5 35 18 05\r\nQ E3 01 03 00 03 00\r\nN W 03D5 0018 01 0001\r\nN W 03D4 010D 01 0001\r\n")==output);
        assert(strstr(output,"W 03D5 0018 01 0001\r\nL 03D5 3508 05 0001\r\nR 03CC 0067 00 0006\r\n"));
        assert(strstr(output,"W 03C5 00FE 00 0001\r\nZ\r\nT 0003 00 04 00 42\r\n"));
        puts("PASS: bounded chronological capture, retained loss, post-loss I/O, exact omission counts and terminal flags");
    }
    return 0;
}
