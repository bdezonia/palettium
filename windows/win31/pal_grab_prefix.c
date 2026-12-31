/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_grab_prefix.h"

static unsigned word(const unsigned char *p)
{
    return p[0]|((unsigned)p[1]<<8);
}

int pal_grab_region(const unsigned char *p,unsigned length,unsigned long expected_vm,
                    unsigned rows,PAL_GrabRegion *out)
{
    unsigned l,t,r,b,x,y,h;
    unsigned long vm;
    PAL_GrabRegion result;
    if(!p || length<PAL_EP_BYTES || !out || !rows || rows>25 || !expected_vm) return 0;
    vm=word(p+PAL_EP_VM)|((unsigned long)word(p+PAL_EP_VM+2)<<16);
    if(vm!=expected_vm) return 0;
    result.dc=word(p+PAL_EP_DC);
    l=word(p+PAL_EP_LEFT); t=word(p+PAL_EP_TOP);
    r=word(p+PAL_EP_RIGHT); b=word(p+PAL_EP_BOTTOM);
    x=word(p+PAL_EP_X); y=word(p+PAL_EP_Y);
    h=16*rows;
    /* Only nonnegative client rectangles and in-image scroll positions.
     * Bound the inputs before doing 16-bit coordinate arithmetic. */
    if(!result.dc || l>=r || t>=b || r>32767u || b>32767u ||
       x>=640 || y>=h || l>=640-x || t>=h-y) return 0;
    if(b>h-y) b=h-y;
    result.first=(t+y)/16;
    result.count=(b+y+15)/16-result.first;
    result.x=-(int)x;
    result.y=(int)(result.first*16)-(int)y;
    *out=result;
    return 1;
}
