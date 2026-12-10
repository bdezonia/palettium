/* SPDX-License-Identifier: Apache-2.0 */
#include "../windows/win31/vxd/palquery.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static PAL_QueryFrame request(void)
{
    PAL_QueryFrame f;
    f.eax=0xabcd0000UL|PAL_Q_AX; f.ebx=0xabcd0000UL|PAL_Q_BX;
    f.ecx=0xabcd0000UL|PAL_Q_CX; f.edx=0xabcd0000UL|PAL_Q_DX;
    f.esi=0xabcd0000UL|PAL_Q_SI; f.edi=0xabcd0000UL|PAL_Q_DI;
    f.ebp=123; f.reserved=432;
    return f;
}
int main(void)
{
    PAL_Query q;
    PAL_QueryFrame f, original;
    unsigned long *words[6];
    unsigned i;
    memset(&q,0,sizeof(q));
    f=request(); original=f;
    assert(!pal_query_reply(&q,2,&f));
    assert(!memcmp(&f,&original,sizeof(f)));
    assert(pal_query_control(&q,1,1,2)==PAL_Q_FAIL);
    assert(!q.install_requested);
    memset(&q,0,sizeof(q));
    assert(pal_query_control(&q,0,0,0)==PAL_Q_OK);
    assert(pal_query_control(&q,1,1,1)==PAL_Q_INSTALL);
    assert(pal_query_control(&q,1,1,1)==PAL_Q_OK);
    f=request();
    assert(pal_query_reply(&q,2,&f));
    assert(f.edx==0xabcd0001UL && f.ecx==0xabcd0003UL);
    assert(pal_query_control(&q,2,0,0)==PAL_Q_OK);
    assert(pal_query_control(&q,3,1,0)==PAL_Q_OK);
    assert(pal_query_control(&q,7,2,0)==PAL_Q_OK);
    assert(pal_query_control(&q,8,2,0)==PAL_Q_OK);
    assert(pal_query_control(&q,9,2,0)==PAL_Q_OK);
    f=request();
    assert(pal_query_reply(&q,2,&f));
    assert(f.eax==0xabcd504cUL && f.ebx==0xabcd0229UL);
    assert(f.ecx==0xabcd038fUL && f.edx==0xabcd0007UL);
    assert(f.esi==0xabcd0004UL && f.edi==0xabcd0002UL);
    assert(f.ebp==123 && f.reserved==432);
    words[0]=&f.eax; words[1]=&f.ebx; words[2]=&f.ecx;
    words[3]=&f.edx; words[4]=&f.esi; words[5]=&f.edi;
    for(i=0;i<6;i++) {
        f=request(); *words[i]^=1; original=f;
        assert(!pal_query_reply(&q,2,&f));
        assert(!memcmp(&f,&original,sizeof(f)));
    }
    f=request();
    assert(pal_query_reply(&q,3,&f) && f.edx==0xabcd0003UL);
    assert(pal_query_control(&q,12,2,0)==PAL_Q_OK);
    f=request();
    assert(pal_query_reply(&q,2,&f) && f.edx==0xabcd0003UL);
    assert(f.ecx==0xabcd138fUL && f.edi==0xabcd0000UL);
    assert(pal_query_control(&q,32,2,0)==PAL_Q_OK);
    assert(q.seen==0x138fUL);
    puts("PASS: native query gate, lifecycle bitmap, exact signature and reply boundaries");
    return 0;
}
