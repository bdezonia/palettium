/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_grab_read.h"
#include <limits.h>

typedef char pal_grab_frame_size[(sizeof(PAL_VddTextFrame)==PAL_GRAB_BYTES)?1:-1];

const PAL_GrabImage *pal_grab_current(const PAL_GrabReader *r)
{
    if(!r || !r->visible || r->visible>2) return 0;
    return &r->image[r->visible-1];
}

static unsigned long query(PAL_GrabExchange call,void *cookie,unsigned long vm,
                           unsigned long generation,unsigned repaint)
{
    PAL_GrabRegs a;
    a.ax=PAL_PM_GRAB_QUERY; a.bx=vm; a.si=repaint;
    a.cx=a.dx=a.di=0;
    if(call(cookie,&a)!=1 || a.ax!=PAL_PM_GRAB_REPLY || a.bx!=vm ||
       a.cx!=generation || a.si!=PAL_GRAB_BYTES || a.di) return 0;
#if ULONG_MAX > 0xffffffffUL
    if(a.dx>0xffffffffUL) return 0;
#endif
    return a.dx;
}

int pal_grab_read(PAL_GrabReader *r,PAL_GrabExchange call,void *cookie,
                  unsigned long vm,unsigned long generation,unsigned repaint)
{
    PAL_GrabRegs a;
    unsigned long ticket,words[6];
    unsigned i,offset,index;
    unsigned char *dst,byte;
    PAL_GrabImage *next;
    if(!r || r->busy || r->visible>2 || !call || !vm || !generation || repaint>1) return 0;
#if ULONG_MAX > 0xffffffffUL
    if(vm>0xffffffffUL || generation>0xffffffffUL) return 0;
#endif
    r->busy=1;
    ticket=query(call,cookie,vm,generation,repaint);
    if(!ticket) goto refuse;
    index=r->visible==1?1:0;
    next=&r->image[index];
    dst=(unsigned char *)&next->frame;
    for(offset=0;offset<PAL_GRAB_BYTES;offset+=PAL_GRAB_BLOCK) {
        a.ax=PAL_PM_GRAB_READ; a.bx=vm; a.cx=generation;
        a.dx=ticket; a.si=offset; a.di=0;
        if(call(cookie,&a)!=1) goto refuse;
        words[0]=a.ax; words[1]=a.bx; words[2]=a.cx;
        words[3]=a.dx; words[4]=a.si; words[5]=a.di;
        for(i=0;i<PAL_GRAB_BLOCK;++i) {
            byte=(unsigned char)(words[i/4]>>(8*(i%4)));
            if(offset+i<PAL_GRAB_BYTES) dst[offset+i]=byte;
            else if(byte) goto refuse;
        }
    }
    /* A pending update may have become a repaint during the copy. */
    if(query(call,cookie,vm,generation,repaint)!=ticket) goto refuse;
    next->vm=vm; next->generation=generation; next->ticket=ticket;
    r->visible=index+1;
    r->busy=0;
    return 1;
refuse:
    r->busy=0;
    return 0;
}
