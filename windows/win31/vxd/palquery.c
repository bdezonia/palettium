/* SPDX-License-Identifier: Apache-2.0 */
#include "palquery.h"
#include <stddef.h>
#ifdef __WATCOMC__
typedef char pal_query_size[(sizeof(PAL_Query)==28)?1:-1];
typedef char pal_query_frame_size[(sizeof(PAL_QueryFrame)==32)?1:-1];
typedef char pal_query_frame_offsets[(offsetof(PAL_QueryFrame,edi)==0 &&
    offsetof(PAL_QueryFrame,esi)==4 && offsetof(PAL_QueryFrame,ebx)==16 &&
    offsetof(PAL_QueryFrame,edx)==20 && offsetof(PAL_QueryFrame,ecx)==24 &&
    offsetof(PAL_QueryFrame,eax)==28)?1:-1];
#endif

/* The installation request is final for this instance. The bridge
 * invokes one hook service; failure terminates initialization.
 * After a successful hook there is no further failure/unload request. */
int PAL_LIFE_CALL pal_query_control(PAL_Query *q,unsigned long msg,
                                  unsigned long handle,unsigned long queried)
{
    int result;
    if (!q) return msg==1 ? PAL_Q_FAIL : PAL_Q_OK;
    if(msg<=15) q->seen|=1UL<<msg;
    if(msg==1 && q->install_requested) return PAL_Q_OK;
    result=pal_life_step(&q->life,msg,handle,queried);
    if(result==PAL_LIFE_REPORT) q->passed=1;
    if(msg==1) {
        if(result!=PAL_LIFE_OK) return PAL_Q_FAIL;
        q->install_requested=1;
        return PAL_Q_INSTALL;
    }
    return PAL_Q_OK;
}

static unsigned low(unsigned long v) { return (unsigned)(v&0xffffUL); }
static void put(unsigned long *v,unsigned x)
{
    *v=(*v&~0xffffUL)|(unsigned long)(x&0xffffu);
}

/* Read only our resident aggregate; modify exactly six low client words
 * on the complete private test signature. No client-supplied addresses
 * or memory access. CF for chaining is supplied by the native wrapper. */
int PAL_LIFE_CALL pal_query_reply(const PAL_Query *q,unsigned long handle,
                                 PAL_QueryFrame *f)
{
    unsigned flags=0;
    if(!q || !f || !q->install_requested ||
       low(f->eax)!=PAL_Q_AX || low(f->ebx)!=PAL_Q_BX ||
       low(f->ecx)!=PAL_Q_CX || low(f->edx)!=PAL_Q_DX ||
       low(f->esi)!=PAL_Q_SI || low(f->edi)!=PAL_Q_DI) return 0;
    if(q->life.system) flags|=1;
    if(q->passed) flags|=2;
    if(handle && handle==q->life.guest) flags|=4;
    put(&f->eax,PAL_Q_REPLY);
    put(&f->ebx,PAL_Q_SI);
    put(&f->ecx,low(q->seen));
    put(&f->edx,flags);
    put(&f->esi,low(q->life.stage));
    put(&f->edi,low(q->life.guest_stage));
    return 1;
}
