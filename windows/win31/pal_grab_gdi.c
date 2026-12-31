/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_grab_gdi.h"
#include <string.h>

int pal_grab_paint(HDC dc,int x,int y,const PAL_VddTextFrame *frame,
                   unsigned first,unsigned count,int blink,int cursor,PAL_GrabBand *work)
{
    BITMAPINFOHEADER *h;
    unsigned i,j;
    int completed=0;
    if(!dc || !frame || !work || first>=25 || !count || count>25-first) return -1;
    h=&work->info.header;
    memset(h,0,sizeof(*h));
    h->biSize=sizeof(*h);
    h->biWidth=640;
    h->biHeight=16;
    h->biPlanes=1;
    h->biBitCount=4;
    h->biCompression=BI_RGB;
    h->biSizeImage=sizeof(work->bits);
    h->biClrUsed=16;
    if(!pal_grab_colors(frame,(unsigned char *)work->info.colors,64)) return -1;
    /* GDI consumes bottom-up rows within each independently described DIB. */
    for(i=0;i<count;++i) {
        for(j=0;j<16;++j)
            if(!pal_grab_line(frame,16*(first+i)+j,blink,cursor,work->bits[15-j],320))
                return -1;
        if(SetDIBitsToDevice(dc,x,y+(int)(16*i),640,16,0,0,0,16,
            work->bits,(LPBITMAPINFO)&work->info,DIB_RGB_COLORS)==16) ++completed;
    }
    return completed;
}
