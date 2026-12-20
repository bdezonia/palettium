/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_lab_trace.h"
#include "pal_vdd_bus.h"

/* This is a separate debug card, not a video backend operation; only
 * the explicit lab compiler define may enable these fixed byte writes.
 * No detection by arbitrary I/O, no ISR, no allocation or VMM calls. */
#ifdef PAL_VDD_LAB_TRACE
static unsigned started,frozen,red;
static void reg(unsigned index,unsigned value)
{
    pal_vdd_os_out8(0x7au,index);
    pal_vdd_os_out8(0x7bu,value&255u);
}
static void start(void)
{
    if(!started) {
        /* Only the known ISABugger registers, no destructive reset. */
        started=1;
        reg(0,0); reg(1,0);
    }
}
void pal_vdd_lab_mark(unsigned stage,unsigned detail)
{
    if(frozen) return;
    start();
    reg(4,stage); reg(2,detail);
}
void pal_vdd_lab_layout(unsigned stage,unsigned detail,unsigned flags)
{
    if(frozen) return;
    start();
    reg(1,flags);
    pal_vdd_lab_mark(stage,detail);
}
void pal_vdd_lab_control(unsigned message)
{
    if(frozen) return;
    start();
    reg(1,message);
    pal_vdd_lab_mark(0x10u,message);
}
void pal_vdd_lab_freeze(unsigned reason)
{
    if(frozen) return;
    start();
    frozen=1;
    red=reason&15u;
    reg(0,red);
}
void pal_vdd_lab_exit(unsigned outcome)
{
    unsigned prior=red&0xf0u;
    if(!frozen || !outcome || outcome>0xf0u || (outcome&15u)) return;
    /* Only the red bank changes. Keep the terminal cause, and make
     * exit failure sticky if a repeated terminal message arrives. */
    if(prior && prior!=0x20u && prior!=0x40u) return;
    red=(red&15u)|outcome;
    reg(0,red);
}
#endif

/* Real lab ordinal 0Dh remains terminal. This entry never claims that
 * service succeeded. Ordinary untraced builds make no diagnostic I/O. */
void PAL_LIFE_CALL pal_vdd_lab_update_stop(void)
{
    PAL_TRACE(0x64u,0x0du);
    PAL_TRACE_FREEZE(2u);
}
