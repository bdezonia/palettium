/* SPDX-License-Identifier: Apache-2.0 */
#include "pallife.h"
#include <limits.h>

#ifdef __WATCOMC__
typedef char pal_life_size_check[(sizeof(PAL_Life)==16)?1:-1];
#endif

static int valid(unsigned long h)
{
#if ULONG_MAX > 0xffffffffUL
    if(h>0xffffffffUL) return 0;
#endif
    return h!=0;
}

int PAL_LIFE_CALL pal_life_step(PAL_Life *s,unsigned long message,
                               unsigned long handle,unsigned long queried)
{
    if(!s) return message==1 ? PAL_LIFE_FAIL_INIT : PAL_LIFE_OK;
    switch(message) {
    case 1: /* Device_Init: validate first system VM identity */
        if(s->stage || !valid(handle) || handle!=queried) {
            s->stage=4; /* terminal, no report */
            return PAL_LIFE_FAIL_INIT;
        }
        s->system=handle;
        s->stage=1;
        break;
    case 2: /* Init_Complete; EBX not used */
        if(s->stage==1) s->stage=2;
        break;
    case 3: /* Sys_VM_Init */
        if(s->stage==2 && handle==s->system) s->stage=3;
        else if(s->stage<3) s->stage=4;
        break;
    case 4: /* Sys_VM_Terminate */
    case 5: /* System_Exit */
    case 6: /* Sys_Critical_Exit */
        s->stage=4;
        break;
    case 7: /* Create_VM */
        if(s->stage==3 && valid(handle) && handle!=s->system &&
           !s->guest) {
            s->guest=handle;
            s->guest_stage=1;
        }
        break;
    case 8: /* VM_Critical_Init */
        if(s->stage==3 && s->guest && handle==s->guest &&
           s->guest_stage==1) s->guest_stage=2;
        break;
    case 9: /* VM_Init */
        if(s->stage==3 && s->guest && handle==s->guest &&
           s->guest_stage==2) {
            s->stage=4; /* consume before calling native SHELL, no replay */
            return PAL_LIFE_REPORT;
        }
        break;
    case 10: /* VM_Terminate */
    case 11: /* VM_Not_Executable */
    case 12: /* Destroy_VM */
        if(s->guest && handle==s->guest) {
            s->guest=0;
            s->guest_stage=0;
        }
        break;
    default:
        break;
    }
    return PAL_LIFE_OK;
}
