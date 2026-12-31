/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_grab_text.h"

/* One DIB row fits in a small Win16 buffer. No VMM or hardware access. */
int pal_grab_line(const PAL_VddTextFrame *f,unsigned y,int blink_on,int cursor_on,
                  unsigned char *dst,unsigned capacity)
{
    unsigned cell,x,row,addr,start,end,bits,attr,fg,bg,pair;
    if(!f || !dst || capacity<320 || y>=400 || f->hidden) return 0;
    row=y&15u;
    addr=((unsigned)f->cursor[2]<<8)|f->cursor[3];
    start=f->cursor[0]&31u;
    end=f->cursor[1]&31u;
    cursor_on=cursor_on && !(f->cursor[0]&32u) && row>=start && row<=end;
    cell=(y>>4)*80u;
    for(x=0;x<80;++x,++cell) {
        bits=f->glyph[f->cells[2*cell]][row];
        attr=f->cells[2*cell+1];
        fg=attr&15u;
        bg=attr>>4;
        if(f->mode&8u) {
            bg&=7u;
            if(!blink_on && (attr&128u)) bits=0;
        }
        if(cursor_on && cell==addr) bits=255u;
        for(pair=0;pair<4;++pair) {
            *dst++=(unsigned char)(((bits&128u?fg:bg)<<4)|(bits&64u?fg:bg));
            bits<<=2;
        }
    }
    return 1;
}

int pal_grab_colors(const PAL_VddTextFrame *f,unsigned char *dst,unsigned capacity)
{
    unsigned i,index,c,v;
    if(!f || !dst || capacity<64 || f->hidden) return 0;
    for(i=0;i<16;++i) {
        index=f->palette[i&f->planes]&63u;
        if(f->mode&128u) index=(index&15u)|((f->select_color&3u)<<4);
        index=(index|((f->select_color&12u)<<4))&f->pel_mask;
        for(c=3;c;--c) {
            v=f->dac[index][c-1]&63u;
            *dst++=(unsigned char)((v<<2)|(v>>4));
        }
        *dst++=0;
    }
    return 1;
}
