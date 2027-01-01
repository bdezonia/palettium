/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PAL_LIVE_H
#define PAL_LIVE_H
#include <stddef.h>
#include "pal_grab_text.h"
#include "pal_grab_check.h"
/* Lab sender uses DAC 0..15 only. Reserve 240..244 for a sequence,
 * initial-frame identity and checksum. All components stay six-bit.
 * Sum the complete frame with just the six checksum digits zeroed. */
#define PAL_LIVE_OFFSET (offsetof(PAL_VddTextFrame,dac)+240u*3u)
#define PAL_LIVE_COUNT 10u
#define PAL_WATCH_COUNT 60u
static unsigned long pal_live_part(const PAL_VddTextFrame *f,unsigned first,
                                    unsigned end,unsigned long s)
{
    const unsigned char *p=(const unsigned char *)f;
    unsigned i;
    for(i=first;i<end;++i)
        s=(s*33UL+((i>=PAL_LIVE_OFFSET+9 && i<PAL_LIVE_OFFSET+15)?0:p[i]))&0xffffffffUL;
    return s;
}
static unsigned long pal_live_sum(const PAL_VddTextFrame *f)
{
    return pal_live_part(f,0,sizeof(*f),1UL);
}
#ifdef PAL_CAPTURE
static void pal_live_begin(PAL_VddTextFrame *f,unsigned long seed,unsigned seq)
{
    unsigned char *p=(unsigned char *)f+PAL_LIVE_OFFSET;
    unsigned i;
    p[0]=36; p[1]=5; p[2]=(unsigned char)seq;
    for(i=0;i<6;++i) { p[3+i]=(unsigned char)(seed&63); seed>>=6; }
}
static void pal_live_finish(PAL_VddTextFrame *f,unsigned long s)
{
    unsigned char *p=(unsigned char *)f+PAL_LIVE_OFFSET;
    unsigned i;
    for(i=0;i<6;++i) { p[9+i]=(unsigned char)(s&63); s>>=6; }
}
static void pal_live_stamp(PAL_VddTextFrame *f,unsigned long seed,unsigned seq)
{
    pal_live_begin(f,seed,seq);
    pal_live_finish(f,pal_live_sum(f));
}
#else
static unsigned pal_live_verify(const PAL_VddTextFrame *f,unsigned long seed)
{
    const unsigned char *p=(const unsigned char *)f+PAL_LIVE_OFFSET;
    unsigned i;
    unsigned long s;
    if(p[0]!=36 || p[1]!=5 || !p[2] || p[2]>PAL_WATCH_COUNT) return 0;
    s=pal_live_sum(f);
    for(i=0;i<6;++i) {
        if(p[3+i]!=(seed&63) || p[9+i]!=(s&63)) return 0;
        seed>>=6; s>>=6;
    }
    return p[2];
}
#endif
#endif
