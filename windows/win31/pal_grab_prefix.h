/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PAL_GRAB_PREFIX_H
#define PAL_GRAB_PREFIX_H
/* Observed prefix only, not the size of EXTPAINTSTRUC. */
enum { PAL_EP_DC=0, PAL_EP_LEFT=4, PAL_EP_TOP=6, PAL_EP_RIGHT=8,
       PAL_EP_BOTTOM=10, PAL_EP_X=44, PAL_EP_Y=46, PAL_EP_API=104,
       PAL_EP_VM=132, PAL_EP_BYTES=136 };
typedef struct PAL_GrabRegion {
    unsigned dc,first,count;
    int x,y;
} PAL_GrabRegion;
/* Trusted local copy. The caller supplies the clip via the paint DC. */
int pal_grab_region(const unsigned char *,unsigned length,unsigned long expected_vm,
                    unsigned rows,PAL_GrabRegion *);
#endif
