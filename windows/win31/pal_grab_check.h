/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PAL_GRAB_CHECK_H
#define PAL_GRAB_CHECK_H
/* Accidental corruption check shared by the two 16-bit clients. */
static unsigned long pal_frame_check(const PAL_VddTextFrame *frame)
{
    const unsigned char *p=(const unsigned char *)frame;
    unsigned long sum=1;
    unsigned i;
    for(i=0;i<sizeof(*frame);++i) sum=(sum*33UL+p[i])&0xffffffffUL;
    return sum;
}
#endif
