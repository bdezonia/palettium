/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_grab_read.h"
#include <limits.h>
#include <string.h>

typedef char pal_grab_frame_size[(sizeof(PAL_VddTextFrame)==PAL_GRAB_BYTES)?1:-1];

const PAL_GrabImage *pal_grab_current(const PAL_GrabReader *r)
{
    if(!r || !r->visible || r->visible>2) return 0;
    return &r->image[r->visible-1];
}

int pal_grab_connect(PAL_GrabReader *r,PAL_GrabExchange call,void *cookie)
{
    PAL_GrabRegs a;
    if(!r || r->busy) return 0;
    r->busy=1;
    r->visible=0;
    r->endpoint=0;
    r->cookie=0;
    a.ax=PAL_PM_GRAB_QUERY; a.si=PAL_GRAB_IDENTIFY;
    a.bx=a.cx=a.dx=a.di=0;
    if(call && call(cookie,&a)==1 && a.ax==PAL_PM_GRAB_REPLY &&
       a.bx==PAL_GRAB_PROVIDER && a.cx==PAL_GRAB_REVISION &&
       a.dx==PAL_GRAB_BLOCK && a.si==PAL_GRAB_BYTES && a.di==PAL_GRAB_MAP_BITS) {
        r->endpoint=call;
        r->cookie=cookie;
    }
    r->busy=0;
    return r->endpoint!=0;
}

static unsigned long query(PAL_GrabExchange call,void *cookie,unsigned long vm,
                           unsigned long generation,unsigned repaint,
                           unsigned long base,unsigned long *echo,unsigned *literal)
{
    PAL_GrabRegs a;
    a.ax=PAL_PM_GRAB_QUERY; a.bx=vm; a.si=repaint;
    a.cx=literal?PAL_GRAB_CHOOSE:0; a.di=0; a.dx=base;
    if(call(cookie,&a)!=1 || a.ax!=PAL_PM_GRAB_REPLY || a.bx!=vm ||
       a.cx!=generation || (a.di && a.di!=base)) return 0;
    if(literal) *literal=(a.si&PAL_GRAB_LITERAL)!=0;
    if(a.si!=PAL_GRAB_BYTES && (!literal || a.di ||
       a.si!=(PAL_GRAB_BYTES|PAL_GRAB_LITERAL))) return 0;
    if(echo) *echo=a.di;
#if ULONG_MAX > 0xffffffffUL
    if(a.dx>0xffffffffUL) return 0;
#endif
    return a.dx;
}

int pal_grab_read(PAL_GrabReader *r,PAL_GrabExchange call,void *cookie,
                  unsigned long vm,unsigned long generation,unsigned repaint)
{
    PAL_GrabRegs a;
    unsigned long ticket,words[6],map[12],base=0,echo=0;
    const PAL_GrabImage *old;
    unsigned i,offset,index,block,literal=0;
    unsigned char *dst,byte;
    PAL_GrabImage *next;
    if(!r || r->busy || r->visible>2 || !call || !vm || !generation || repaint>1) return 0;
#if ULONG_MAX > 0xffffffffUL
    if(vm>0xffffffffUL || generation>0xffffffffUL) return 0;
#endif
    if(r->endpoint!=call || r->cookie!=cookie) return 0;
    r->busy=1;
    old=pal_grab_current(r);
    if(old && old->vm==vm && old->generation==generation && !repaint)
        base=old->ticket;
    ticket=query(call,cookie,vm,generation,repaint,base,&echo,&literal);
    if(!ticket) goto refuse;
    if(old && old->vm==vm && old->generation==generation && old->ticket==ticket) {
        r->busy=0;
        return 1;
    }
    index=r->visible==1?1:0;
    next=&r->image[index];
    dst=(unsigned char *)&next->frame;
    if(!literal) {
        if(echo && (!old || echo!=old->ticket)) goto refuse;
        for(i=0;i<12;i+=6) {
            a.ax=i?PAL_PM_GRAB_MAP1:PAL_PM_GRAB_MAP0;
            a.bx=vm; a.cx=generation; a.dx=ticket; a.si=echo; a.di=0;
            if(call(cookie,&a)!=1) goto refuse;
            map[i]=a.ax; map[i+1]=a.bx; map[i+2]=a.cx;
            map[i+3]=a.dx; map[i+4]=a.si; map[i+5]=a.di;
        }
        /* 371 blocks use 19 bits of the final word. */
        if(map[11]>>19) goto refuse;
        if(echo) memcpy(dst,&old->frame,sizeof(old->frame));
        else if(!(map[0]&1UL) || !(map[11]&(1UL<<18))) goto refuse;
    }
    for(offset=0;offset<PAL_GRAB_BYTES;offset+=PAL_GRAB_BLOCK) {
        block=offset/PAL_GRAB_BLOCK;
        if(!literal && !(map[block/32]&(1UL<<(block%32)))) {
            if(!echo) memcpy(dst+offset,dst+offset-PAL_GRAB_BLOCK,PAL_GRAB_BLOCK);
            continue;
        }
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
    if(query(call,cookie,vm,generation,repaint,0,0,0)!=ticket) goto refuse;
    next->vm=vm; next->generation=generation; next->ticket=ticket;
    r->visible=index+1;
    r->busy=0;
    return 1;
refuse:
    r->busy=0;
    return 0;
}
