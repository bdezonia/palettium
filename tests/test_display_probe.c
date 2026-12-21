/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_post_probe.h"
#include "pal_vm_events.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static PAL_PostProbe probe;
static unsigned sends;
static unsigned long scheduled;
static int immediate;
PAL_PostProbe * PAL_LIFE_CALL pal_post_probe_state(void) { return &probe; }
void PAL_LIFE_CALL pal_display_queue(unsigned long vm,unsigned long ticket)
{
    assert(vm==100);
    scheduled=ticket;
    if(immediate) pal_display_event_native(vm,ticket);
}
int PAL_LIFE_CALL pal_display_send(unsigned long vm,unsigned long ticket,unsigned long boost)
{
    assert(vm==101 && ticket==scheduled && !boost);
    ++sends;
    if(immediate) pal_display_done_native(ticket,1);
    return 1;
}
static unsigned request(unsigned long vm,unsigned op,unsigned long *ticket)
{
    PAL_QueryFrame f;
    memset(&f,0,sizeof(f));
    f.eax=PAL_POST_AX; f.ebx=PAL_POST_BX; f.ecx=PAL_POST_CX; f.edx=PAL_POST_DX;
    f.esi=PAL_POST_VERSION; f.edi=op;
    assert(pal_post_probe_reply(&probe,vm,&f)==1);
    assert(f.eax==PAL_POST_REPLY && f.ebx==PAL_POST_VERSION);
    *ticket=f.edx|(f.esi<<16);
    return (unsigned)f.ecx;
}
int main(void)
{
    PAL_QueryFrame unrelated;
    unsigned long a,b,other;
    memset(&unrelated,0,sizeof(unrelated));
    assert(!pal_post_probe_reply(&probe,101,&unrelated));
    assert(request(101,PAL_POST_START,&a)==PAL_POST_REFUSED);
    assert(pal_post_probe_control(&probe,PAL_VM_DEVICE_INIT,100,100)==PAL_Q_INSTALL);
    assert(request(100,PAL_POST_START,&a)==PAL_POST_REFUSED);
    assert(request(101,PAL_POST_START,&a)==PAL_POST_QUEUED && a);
    assert(request(102,PAL_POST_STATUS,&other)==PAL_POST_REFUSED && !other);
    assert(request(101,PAL_POST_START,&other)==PAL_POST_REFUSED && !other);
    pal_display_done_native(a,1); /* early completion */
    pal_display_event_native(101,a); /* wrong scheduled VM */
    assert(request(101,PAL_POST_STATUS,&other)==PAL_POST_FAILED && !sends);
    assert(request(101,PAL_POST_START,&b)==PAL_POST_QUEUED && b>a);
    pal_display_event_native(100,b);
    assert(request(101,PAL_POST_STATUS,&other)==PAL_POST_SENT && other==b && sends==1);
    (void)pal_post_probe_control(&probe,PAL_VM_DESTROY,101,0);
    pal_display_done_native(b,1);
    assert(request(101,PAL_POST_STATUS,&other)==PAL_POST_REFUSED);
    immediate=1;
    assert(request(101,PAL_POST_START,&a)==PAL_POST_DONE && a>b);
    pal_display_done_native(b,0);
    assert(request(101,PAL_POST_STATUS,&other)==PAL_POST_DONE && other==a && sends==2);
    (void)pal_post_probe_control(&probe,PAL_VM_SYSTEM_EXIT,100,0);
    assert(request(101,PAL_POST_START,&other)==PAL_POST_REFUSED);
    puts("PASS: DOS display request/reply, matched completion, stale VM and synchronous delivery");
    return 0;
}
