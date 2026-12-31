/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PAL_GRAB_GDI_H
#define PAL_GRAB_GDI_H
#include <windows.h>
#include "pal_grab_text.h"
typedef struct PAL_GrabBand {
    struct {
        BITMAPINFOHEADER header;
        RGBQUAD colors[16];
    } info;
    unsigned char bits[16][320];
} PAL_GrabBand;

/* Caller owns the workspace and DC. Return completed text rows or -1. */
int pal_grab_paint(HDC dc,int x,int y,const PAL_VddTextFrame *frame,
                   unsigned first,unsigned count,int blink,int cursor,PAL_GrabBand *work);
#endif
