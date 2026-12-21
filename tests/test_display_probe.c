/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_post_probe.h"
#include "pal_vm_events.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static PAL_PostProbe probe;
static unsigned sends,arms,cancels,arm_fail,early;
static unsigned long timer_ticket;
unsigned long PAL_LIFE_CALL pal_timer_arm(unsigned long vm,unsigned long ticket)
{
    assert(vm==101 && ticket);
    ++arms; timer_ticket=ticket;
    if(early) pal_timer_expired(ticket,vm);
    return arm_fail?0:23;
}
void PAL_LIFE_CALL pal_timer_cancel(unsigned long timer)
{
    assert(timer==23 && !probe.timer && !probe.post.ticket);
    ++cancels;
}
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
    immediate=0;
    arm_fail=1;
    assert(request(101,PAL_POST_TIMED,&a)==PAL_POST_FAILED && a && !probe.fired && !probe.timer);
    arm_fail=0;
    assert(request(101,PAL_POST_TIMED,&a)==PAL_POST_WAIT_TIMER && a==timer_ticket);
    assert(request(101,PAL_POST_TIMED,&other)==PAL_POST_REFUSED && arms==2);
    (void)pal_post_probe_control(&probe,PAL_VM_SUSPEND,101,0);
    assert(cancels==1);
    assert(request(101,PAL_POST_TIMED,&b)==PAL_POST_WAIT_TIMER && b>a);
    pal_timer_expired(a,101);
    assert(!probe.fired && probe.timer==23);
    pal_timer_expired(b,102);
    assert(!probe.fired && !probe.timer && probe.post.stage==PAL_POST_FAILED);
    assert(request(101,PAL_POST_TIMED,&a)==PAL_POST_WAIT_TIMER);
    pal_timer_expired(a,101);
    assert(probe.fired && !probe.timer && probe.post.stage==PAL_POST_QUEUED);
    pal_timer_expired(a,101);
    pal_display_event_native(100,a); pal_display_done_native(a,1);
    assert(request(101,PAL_POST_STATUS,&other)==PAL_POST_DONE && a==other && sends==3);
    early=immediate=1;
    assert(request(101,PAL_POST_TIMED,&a)==PAL_POST_DONE && probe.fired && !probe.timer);
    assert(sends==4 && cancels==1);
    (void)pal_post_probe_control(&probe,PAL_VM_SYSTEM_EXIT,100,0);
    assert(request(101,PAL_POST_START,&other)==PAL_POST_REFUSED);
    puts("PASS: DOS display request/reply, matched completion, stale VM and synchronous delivery");
    return 0;
}
