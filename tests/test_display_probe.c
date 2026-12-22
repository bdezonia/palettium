/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_post_probe.h"
#include "pal_vm_events.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static PAL_PostProbe probe;
static unsigned shared_page,missing_system;
static unsigned long current_vm=100;
static unsigned expected_refs;
static unsigned long member;
unsigned long PAL_LIFE_CALL pal_life_next(unsigned long vm)
{
    assert(vm==100 || vm==member);
    return vm==100 && member?member:100;
}
unsigned long PAL_LIFE_CALL pal_bda_current(void) { return current_vm; }
unsigned long PAL_LIFE_CALL pal_bda_reentry(void) { return 0; }
unsigned long PAL_LIFE_CALL pal_bda_high(unsigned long vm)
{
    assert(vm==100 || vm==104 || vm==108);
    return vm==100?0x80000000UL:vm==104?0x81000000UL:0x82000000UL;
}
int PAL_LIFE_CALL pal_bda_pte(unsigned long address,unsigned long *pte)
{
    if(!address && current_vm==100) *pte=0x10007UL;
    else if(missing_system && address==0x80000000UL)
        *pte=missing_system==1?0:missing_system==2?0x10060UL:0x10a00UL;
    else *pte=shared_page || address==0x80000000UL?0x10007UL:0x11007UL;
    return 1;
}
static unsigned cursor_word;
unsigned pal_test_high(unsigned long address)
{
    unsigned long offset=address-pal_bda_high(current_vm)-0x484UL;
    assert(current_vm==108);
    if(offset>=7) {
        unsigned long a=address-pal_bda_high(current_vm);
        assert((a>=0x449 && a<=0x466) || (a>=0x4a8 && a<=0x4ab) ||
               a==0x410 || a==0x411);
        return 0;
    }
    return (unsigned)offset+(cursor_word?0x80u:0u);
}
unsigned pal_test_cursor(unsigned long address)
{
    assert(address==pal_bda_high(current_vm)+0x45eUL);
    return cursor_word;
}
static unsigned marker(unsigned op,unsigned critical,unsigned init)
{
    PAL_QueryFrame f;
    memset(&f,0,sizeof(f));
    f.eax=PAL_POST_AX; f.ebx=PAL_POST_BX; f.ecx=PAL_POST_CX; f.edx=PAL_POST_DX;
    f.esi=PAL_CURSOR_VERSION; f.edi=op;
    assert(pal_post_probe_reply(&probe,current_vm,&f));
    assert(f.eax==PAL_POST_REPLY && f.ebx==PAL_CURSOR_VERSION);
    if(op==PAL_CURSOR_END && f.esi==15)
        assert(f.ecx==critical && f.edx==init && f.edi==PAL_CURSOR_MARK);
    if((op==PAL_HIGH_CRITICAL || op==PAL_HIGH_INIT) && f.esi) {
        unsigned mask=op==PAL_HIGH_INIT?0x8080u:0;
        assert(f.ecx==(0x0100u|mask) && f.edx==(0x0302u|mask) &&
               f.edi==(0x0504u|mask));
    }
    return (unsigned)f.esi;
}
static void check_version(unsigned version,unsigned long vm,unsigned critical,unsigned init,unsigned now)
{
    PAL_QueryFrame f;
    memset(&f,0,sizeof(f));
    f.eax=PAL_POST_AX; f.ebx=PAL_POST_BX; f.ecx=PAL_POST_CX; f.edx=PAL_POST_DX;
    f.esi=version; f.edi=PAL_BDA_QUERY;
    assert(pal_post_probe_reply(&probe,vm,&f));
    assert(f.eax==PAL_POST_REPLY && f.ebx==version);
    assert(f.ecx==critical && f.edx==init && f.edi==now);
    if(version==PAL_BDA_VERSION) assert(f.esi==expected_refs);
}
static void check_bda(unsigned long vm,unsigned critical,unsigned init,unsigned now)
{
    check_version(PAL_BDA_V324,vm,critical,init,now);
}
static unsigned locks,hook_ok;
int PAL_LIFE_CALL pal_poll_install(void) { return (int)hook_ok; }
unsigned long PAL_LIFE_CALL pal_poll_lock(void) { return locks++; }
void PAL_LIFE_CALL pal_poll_unlock(unsigned long saved) { assert(locks && --locks==saved); }
static unsigned sends,arms,cancels,arm_fail,early;
static unsigned long timer_ticket;
unsigned long PAL_LIFE_CALL pal_timer_arm(unsigned long vm,unsigned long ticket,unsigned ms)
{
    assert(locks && (ms==5 || (probe.pair && ms==40)));
    assert(vm==101 && ticket);
    ++arms; timer_ticket=ticket;
    if(early) pal_timer_expired(ticket,vm);
    return (arm_fail==1 || (arm_fail==2 && ms==5))?0:(ms==5?23:24);
}
void PAL_LIFE_CALL pal_timer_cancel(unsigned long timer)
{
    assert((timer==23 || timer==24) && locks);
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
    assert(vm==101 && ticket==scheduled && boost==(probe.poll_won?0x200000UL:0));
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
    (void)pal_post_probe_control(&probe,PAL_VM_SYS_VM_INIT,100,0);
    assert(probe.reference==PAL_REF_OK);
    current_vm=104;
    member=104;
    (void)pal_post_probe_control(&probe,PAL_VM_CREATE,104,0);
    assert(probe.life_count==2 && probe.life_rows[1][0]==0x9017 &&
           probe.life_rows[1][1]==0xc201);
    shared_page=1;
    (void)pal_post_probe_control(&probe,PAL_VM_CRITICAL_INIT,104,0);
    shared_page=0;
    (void)pal_post_probe_control(&probe,PAL_VM_INIT,104,0);
    check_bda(104,PAL_BDA_SHARED,PAL_BDA_PRIVATE,PAL_BDA_PRIVATE);
    check_bda(108,0,0,0);
    member=0;
    (void)pal_post_probe_control(&probe,PAL_VM_DESTROY,104,0);
    assert(!probe.life_live && !(probe.life_rows[probe.life_count-1][1]&PAL_TRACE_MEMBER));
    member=104;
    check_bda(104,0,0,0);
    (void)pal_post_probe_control(&probe,PAL_VM_CREATE,104,0);
    assert(probe.life_live==2 && (probe.life_rows[probe.life_count-1][0]&PAL_TRACE_REUSE));
    check_bda(104,0,0,PAL_BDA_PRIVATE);
    (void)pal_post_probe_control(&probe,PAL_VM_CRITICAL_INIT,104,0);
    (void)pal_post_probe_control(&probe,PAL_VM_INIT,104,0);
    check_bda(104,PAL_BDA_PRIVATE,PAL_BDA_PRIVATE,PAL_BDA_PRIVATE);
    /* Guest is current. Both high pages present, low matches guest.
     * Missing system mapping must leave both guest observations intact. */
    expected_refs=0x1000;
    check_version(PAL_BDA_VERSION,104,0x2449,0x2449,0x2449);
    missing_system=1;
    expected_refs=0x1000;
    check_version(PAL_BDA_VERSION,104,0x2449,0x2449,0x244b);
    check_bda(104,PAL_BDA_PRIVATE,PAL_BDA_PRIVATE,PAL_BDA_ABSENT);
    shared_page=1;
    missing_system=2;
    expected_refs=0x1007;
    check_version(PAL_BDA_VERSION,104,0x2449,0x2449,0x244c);
    missing_system=3;
    expected_refs=0x100f;
    check_version(PAL_BDA_VERSION,104,0x2449,0x2449,0x244c);
    cursor_word=PAL_CURSOR_MARK;
    assert(!marker(PAL_CURSOR_ARM,0,0)); /* tagged descriptor */
    missing_system=2;
    assert(marker(PAL_CURSOR_ARM,0,0)==1);
    (void)pal_post_probe_control(&probe,PAL_VM_CREATE,108,0);
    current_vm=108; cursor_word=0;
    (void)pal_post_probe_control(&probe,PAL_VM_CRITICAL_INIT,108,0);
    cursor_word=0x0102;
    (void)pal_post_probe_control(&probe,PAL_VM_INIT,108,0);
    assert(!marker(PAL_HIGH_INIT,0,0));
    assert(!marker(PAL_CURSOR_END,0,0));
    current_vm=104; cursor_word=PAL_CURSOR_MARK;
    assert(marker(PAL_HIGH_CRITICAL,0,0)==0x106);
    assert(marker(PAL_HIGH_INIT,0,0)==0x186);
    assert(marker(PAL_HIGH_INIT+96,0,0)==0x100);
    assert(marker(PAL_GUEST_MAPS,0,0)==0x177);
    assert(marker(PAL_OWNER_MAPS,0,0)==0x177);
    assert(marker(PAL_CURSOR_END,0,0x102)==15);
    assert(!marker(PAL_HIGH_INIT,0,0));
    assert(!marker(PAL_CURSOR_END,0,0));
    puts("PASS: cursor startup samples, owner and descriptor checks");
    shared_page=missing_system=0;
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
    early=immediate=0;
    assert(request(101,PAL_POST_RACE,&a)==PAL_POST_REFUSED);
    hook_ok=1;
    assert(pal_post_probe_control(&probe,PAL_VM_INIT_COMPLETE,100,0)==PAL_Q_OK);
    assert(request(101,PAL_POST_RACE,&a)==PAL_POST_WAIT_TIMER && probe.polls_left==4);
    pal_poll_observe(102,1); pal_poll_observe(101,0x10);
    assert(probe.polls_left==4);
    pal_poll_observe(101,0x11); pal_poll_observe(101,1); pal_poll_observe(101,1);
    assert(probe.polls_left==1 && probe.timer==23 && !probe.poll_won);
    pal_poll_observe(101,0x11);
    assert(!probe.polls_left && !probe.timer && probe.poll_won && !probe.fired && cancels==2);
    pal_timer_expired(a,101); pal_poll_observe(101,1);
    pal_display_event_native(100,a); pal_display_done_native(a,1);
    assert(request(101,PAL_POST_STATUS,&other)==PAL_POST_DONE && a==other && sends==5);
    assert(request(101,PAL_POST_RACE,&b)==PAL_POST_WAIT_TIMER);
    pal_poll_observe(101,1); pal_timer_expired(b,101); pal_poll_observe(101,1);
    assert(probe.fired && !probe.poll_won && probe.polls_left==3 && cancels==2);
    (void)pal_post_probe_control(&probe,PAL_VM_SUSPEND,101,0);
    assert(request(101,PAL_POST_PAIR,&a)==PAL_POST_WAIT_TIMER);
    assert(probe.short_timer==23 && probe.timer==24 && timer_ticket==a+1);
    pal_timer_expired(a+1,102); pal_timer_expired(a-1,101);
    assert(!probe.order && probe.short_timer==23 && probe.timer==24);
    pal_timer_expired(a+1,101); pal_timer_expired(a+1,101);
    assert(probe.order==PAL_PAIR_SHORT && !probe.short_timer && probe.timer==24);
    pal_timer_expired(a,101);
    assert(probe.order==(PAL_PAIR_LONG|PAL_PAIR_SHORT) && scheduled==a);
    pal_display_event_native(100,a); pal_display_done_native(a,1);
    assert(request(101,PAL_POST_STATUS,&other)==PAL_POST_DONE && other==a);
    assert(request(101,PAL_POST_PAIR,&b)==PAL_POST_WAIT_TIMER && b>a+1);
    pal_timer_expired(b,101); pal_timer_expired(b+1,101);
    assert(probe.post.stage==PAL_POST_FAILED && !probe.timer && !probe.short_timer);
    arm_fail=2;
    assert(request(101,PAL_POST_PAIR,&a)==PAL_POST_FAILED && !probe.timer);
    arm_fail=0;
    assert(request(101,PAL_POST_PAIR,&b)==PAL_POST_WAIT_TIMER);
    (void)pal_post_probe_control(&probe,PAL_VM_SUSPEND,101,0);
    pal_timer_expired(b,101); pal_timer_expired(b+1,101);
    assert(!probe.timer && !probe.short_timer && probe.post.stage==PAL_POST_IDLE);
    probe.sequence=0xfffffffeUL;
    assert(request(101,PAL_POST_PAIR,&a)==PAL_POST_REFUSED && !a);
    assert(!locks);
    (void)pal_post_probe_control(&probe,PAL_VM_SYS_VM_TERMINATE,100,0);
    (void)pal_post_probe_control(&probe,PAL_VM_SYSTEM_EXIT,100,0);
    assert(request(101,PAL_POST_START,&other)==PAL_POST_REFUSED);
    puts("PASS: DOS display request/reply, matched completion, stale VM and synchronous delivery");
    return 0;
}
