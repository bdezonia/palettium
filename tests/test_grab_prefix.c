/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_grab_prefix.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    unsigned char p[136]={0};
    PAL_GrabRegion r;
    unsigned long id=0x87654321UL;
    /* Independent literal positions, including a non-callable API field. */
    p[0]=0x34; p[1]=0x12; p[8]=0x60; p[9]=2; p[11]=1;
    p[44]=16; p[104]=255;
    p[132]=0x21; p[133]=0x43; p[134]=0x65; p[135]=0x87;
    assert(pal_grab_region(p,136,id,16,&r));
    assert(r.dc==0x1234 && r.first==0 && r.count==16 && r.x==-16 && !r.y);
    assert(!pal_grab_region(p,135,id,16,&r));
    assert(!pal_grab_region(p,136,0x4321UL,16,&r));
    assert(!pal_grab_region(p,136,id,26,&r));
    p[46]=7; p[6]=8; p[10]=10; p[11]=0;
    assert(pal_grab_region(p,136,id,25,&r) && !r.first && r.count==2 && r.y==-7);
    p[6]=9;
    assert(pal_grab_region(p,136,id,25,&r) && r.first==1 && r.count==1 && r.y==9);
    p[6]=10;
    assert(!pal_grab_region(p,136,id,25,&r));
    p[6]=0; p[4]=0x70; p[5]=2; p[9]=3;
    assert(!pal_grab_region(p,136,id,25,&r));
    p[4]=p[5]=0; p[46]=143; p[47]=1;
    assert(pal_grab_region(p,136,id,25,&r) && r.first==24 && r.count==1 && r.y==-15);
    p[46]=144;
    assert(!pal_grab_region(p,136,id,25,&r));
    assert(r.first==24 && r.count==1);
    puts("PASS: 3.10 paint prefix, 32-bit VM match, scroll and clipped bands");
    return 0;
}
