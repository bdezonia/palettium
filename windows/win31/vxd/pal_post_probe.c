/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_post_probe.h"
#include "pal_vm_events.h"
#include "pal_update_poll.h"
#if defined(__WATCOMC__) && defined(__386__)
typedef char ProbeSize[sizeof(PAL_PostProbe)==80 ? 1 : -1];
#endif

/* Sample only page-table metadata. Never touch BIOS bytes or expose
 * native addresses to the DOS client. Only one DOS window is tracked. */
static unsigned long high_alias(unsigned long vm)
{
    unsigned long high;
    if(!vm || (vm&3UL) || vm>0xfffffff8UL) return 0;
    high=pal_bda_high(vm);
    if(high<0x100000UL || high>0xffefffffUL || (high&4095UL)) return 0;
    return high;
}

static unsigned sample_bda(unsigned long system,unsigned long guest)
{
    unsigned long sh,gh,sp,gp,first_system=0,first_guest=0;
    unsigned pass;
    if(pal_bda_reentry()) return PAL_BDA_REENTRY;
    sh=high_alias(system);
    gh=high_alias(guest);
    if(!sh || !gh) return PAL_BDA_BAD_HIGH;
    if(sh==gh) return PAL_BDA_SHARED;
    for(pass=0;pass<2;++pass) {
        sp=gp=0xffffffffUL;
        if(!pal_bda_pte(sh,&sp) || !pal_bda_pte(gh,&gp) ||
           sp==0xffffffffUL || gp==0xffffffffUL) return PAL_BDA_PTE_FAILED;
        if(!(sp&1UL) || !(gp&1UL)) return PAL_BDA_ABSENT;
        if(!(gp&2UL)) return PAL_BDA_READ_ONLY;
        if((sp&0xfffff000UL)==(gp&0xfffff000UL)) return PAL_BDA_SHARED;
        sp&=0xfffff007UL;
        gp&=0xfffff007UL;
        if(high_alias(system)!=sh || high_alias(guest)!=gh ||
           (pass && (sp!=first_system || gp!=first_guest))) return PAL_BDA_CHANGED;
        first_system=sp;
        first_guest=gp;
    }
    return PAL_BDA_PRIVATE;
}

static void observe_guest(PAL_PostProbe *p,unsigned long msg,unsigned long vm)
{
    if(!vm || !p->system || vm==p->system || p->closed) return;
    if(msg==PAL_VM_CREATE) {
        p->bda_guest=vm;
        p->bda_critical=p->bda_init=PAL_BDA_MISSING;
    } else if(vm==p->bda_guest) {
        if(msg==PAL_VM_CRITICAL_INIT) p->bda_critical=sample_bda(p->system,vm);
        else if(msg==PAL_VM_INIT) p->bda_init=sample_bda(p->system,vm);
        else if(msg==PAL_VM_TERMINATE || msg==PAL_VM_NOT_EXECUTABLE ||
                msg==PAL_VM_DESTROY) p->bda_guest=0;
    }
}

int PAL_LIFE_CALL pal_post_probe_control(PAL_PostProbe *p,unsigned long msg,
                                         unsigned long vm,unsigned long system)
{
    if(msg==PAL_VM_DEVICE_INIT) {
        if(!system || vm!=system || p->system) return PAL_Q_FAIL;
        p->system=system;
        return PAL_Q_INSTALL;
    }
    observe_guest(p,msg,vm);
    if(msg==PAL_VM_INIT_COMPLETE && p->system && !p->closed && !p->hooked)
        p->hooked=pal_poll_install()!=0;
    if(msg==PAL_VM_SYS_VM_TERMINATE || msg==PAL_VM_SYSTEM_EXIT ||
       msg==PAL_VM_SYS_CRITICAL_EXIT) p->closed=1;
    if(p->closed || (vm==p->post.guest && (msg==PAL_VM_TERMINATE ||
       msg==PAL_VM_NOT_EXECUTABLE || msg==PAL_VM_DESTROY || msg==PAL_VM_SUSPEND))) {
        unsigned long flags=pal_poll_lock();
        unsigned long timer=p->timer,short_timer=p->short_timer;
        p->short_timer=p->pair=p->order=0;
        p->timer=0;
        p->fired=p->poll_mode=p->poll_won=p->polls_left=0;
        p->post.stage=PAL_POST_IDLE;
        p->post.ticket=0;
        p->post.guest=0;
        if(timer) pal_timer_cancel(timer);
        if(short_timer) pal_timer_cancel(short_timer);
        pal_poll_unlock(flags);
    }
    return PAL_Q_OK;
}

/* Publish identity before arming. A callback that wins before arm returns
 * must never leave an already-consumed VMM handle in the record. */
static void start_timer(PAL_PostProbe *p,unsigned long vm,unsigned long ticket)
{
    unsigned long flags=pal_poll_lock();
    unsigned long timer;
    p->post.guest=vm;
    p->post.ticket=ticket;
    p->post.stage=PAL_POST_WAIT_TIMER;
    timer=pal_timer_arm(vm,ticket,5);
    if(p->post.stage==PAL_POST_WAIT_TIMER && p->post.ticket==ticket) {
        p->timer=timer;
        if(!timer) p->post.stage=PAL_POST_FAILED;
    }
    pal_poll_unlock(flags);
}
/* Reserve adjacent tickets under the caller's lock. Arm the longer
 * interval first so observing the short callback first tests the ABI. */
static void start_pair(PAL_PostProbe *p,unsigned long vm,unsigned long ticket)
{
    p->post.guest=vm;
    p->post.ticket=ticket;
    p->post.stage=PAL_POST_WAIT_TIMER;
    p->timer=pal_timer_arm(vm,ticket,40);
    if(p->timer) p->short_timer=pal_timer_arm(vm,ticket+1,5);
    if(!p->short_timer) {
        unsigned long timer=p->timer;
        p->post.stage=PAL_POST_FAILED;
        p->timer=0;
        if(timer) pal_timer_cancel(timer);
    }
}

void PAL_LIFE_CALL pal_timer_expired(unsigned long ticket,unsigned long vm)
{
    PAL_PostProbe *p=pal_post_probe_state();
    unsigned long flags=pal_poll_lock(),post_ticket=0;
    if(ticket && !p->closed && p->post.stage==PAL_POST_WAIT_TIMER) {
        if(p->pair && vm==p->post.guest) {
            if(ticket==p->post.ticket+1 && p->short_timer) {
                p->short_timer=0;
                if(!p->order) p->order=PAL_PAIR_SHORT;
            } else if(ticket==p->post.ticket && p->timer) {
                p->timer=0;
                if(p->order==PAL_PAIR_SHORT) {
                    p->order|=PAL_PAIR_LONG;
                    post_ticket=ticket;
                } else {
                    unsigned long other=p->short_timer;
                    p->short_timer=0;
                    p->post.stage=PAL_POST_FAILED;
                    if(other) pal_timer_cancel(other);
                }
            }
        } else if(!p->pair && p->post.ticket==ticket) {
            p->timer=0;
            if(vm==p->post.guest) { p->fired=1; post_ticket=ticket; }
            else p->post.stage=PAL_POST_FAILED;
        }
        if(post_ticket && !pal_display_post_prepare(&p->post,p->system,vm,post_ticket,0))
            post_ticket=0;
    }
    pal_poll_unlock(flags);
    if(post_ticket) pal_display_queue(p->system,post_ticket);
}

void PAL_LIFE_CALL pal_poll_observe(unsigned long vm,unsigned ah)
{
    PAL_PostProbe *p;
    unsigned long flags,timer,ticket;
    if(ah!=1 && ah!=0x11) return;
    p=pal_post_probe_state();
    if(!p->poll_mode || p->post.stage!=PAL_POST_WAIT_TIMER) return;
    flags=pal_poll_lock();
    if(p->closed || !p->poll_mode || p->post.stage!=PAL_POST_WAIT_TIMER ||
       vm!=p->post.guest || !p->timer || !pal_update_poll_due(&p->polls_left,ah)) {
        pal_poll_unlock(flags);
        return;
    }
    timer=p->timer;
    ticket=p->post.ticket;
    p->timer=0;
    p->poll_won=1;
    pal_timer_cancel(timer);
    if(!pal_display_post_prepare(&p->post,p->system,vm,ticket,1)) ticket=0;
    pal_poll_unlock(flags);
    if(ticket) pal_display_queue(p->system,ticket);
}
static void low(unsigned long *reg,unsigned long value)
{
    *reg=(*reg&0xffff0000UL)|(value&0xffffUL);
}

int PAL_LIFE_CALL pal_post_probe_reply(PAL_PostProbe *p,unsigned long vm,PAL_QueryFrame *f)
{
    unsigned op=(unsigned)(f->edi&0xffffUL),stage=PAL_POST_REFUSED;
    unsigned version=(unsigned)(f->esi&0xffffUL);
    unsigned long ticket=0;
    if((f->eax&0xffffUL)!=PAL_POST_AX || (f->ebx&0xffffUL)!=PAL_POST_BX ||
       (f->ecx&0xffffUL)!=PAL_POST_CX || (f->edx&0xffffUL)!=PAL_POST_DX) return 0;
    if(version==PAL_BDA_VERSION && op==PAL_BDA_QUERY) {
        int live=vm && vm==p->bda_guest && !p->closed;
        low(&f->eax,PAL_POST_REPLY);
        low(&f->ebx,version);
        low(&f->ecx,live?p->bda_critical:PAL_BDA_MISSING);
        low(&f->edx,live?p->bda_init:PAL_BDA_MISSING);
        low(&f->edi,live?sample_bda(p->system,vm):PAL_BDA_MISSING);
        return 1;
    }
    if((version!=PAL_POST_VERSION && version!=PAL_POST_V318 && version!=PAL_POST_V317 && version!=PAL_POST_LEGACY) ||
       (op!=PAL_POST_START && op!=PAL_POST_STATUS &&
        (op!=PAL_POST_TIMED || version==PAL_POST_LEGACY) &&
        (op!=PAL_POST_RACE || (version!=PAL_POST_V318 && version!=PAL_POST_VERSION)) &&
        (op!=PAL_POST_PAIR || version!=PAL_POST_VERSION)))
        return 0;
    if(!p->closed && p->system && vm && vm!=p->system) {
        if(op!=PAL_POST_STATUS) {
            if((op!=PAL_POST_RACE || p->hooked) && p->sequence<=(op==PAL_POST_PAIR?0xfffffffdUL:0xfffffffeUL) &&
               p->post.stage!=PAL_POST_WAIT_TIMER &&
               p->post.stage!=PAL_POST_QUEUED && p->post.stage!=PAL_POST_SENT) {
                ticket=++p->sequence;
                p->pair=op==PAL_POST_PAIR;
                p->order=0;
                p->fired=0;
                p->poll_mode=op==PAL_POST_RACE;
                p->poll_won=0;
                p->polls_left=p->poll_mode?PAL_UPDATE_POLLS:0;
                if(p->pair) {
                    unsigned long flags=pal_poll_lock();
                    ++p->sequence;
                    start_pair(p,vm,ticket);
                    pal_poll_unlock(flags);
                }
                else if(op==PAL_POST_TIMED || op==PAL_POST_RACE) start_timer(p,vm,ticket);
                else if(!pal_display_post_start(&p->post,p->system,vm,ticket,0)) ticket=0;
            }
        } else if(vm==p->post.guest) ticket=p->post.ticket;
        if(ticket) stage=(unsigned)p->post.stage;
    }
    low(&f->eax,PAL_POST_REPLY); low(&f->ebx,version);
    if(version==PAL_POST_V317) low(&f->edi,ticket?p->fired:0);
    if(version==PAL_POST_V318 || version==PAL_POST_VERSION) {
        unsigned detail=p->hooked?4u:0u;
        if(ticket && p->poll_mode)
            detail|=((PAL_UPDATE_POLLS-p->polls_left)<<8)|(p->poll_won?2u:0u);
        if(ticket && p->pair) detail|=p->order;
        if(ticket && p->fired) detail|=1u;
        low(&f->edi,detail);
    }
    low(&f->ecx,stage); low(&f->edx,ticket); low(&f->esi,ticket>>16);
    return 1;
}
void PAL_LIFE_CALL pal_display_event_native(unsigned long vm,unsigned long ticket)
{
    pal_display_post_event(&pal_post_probe_state()->post,vm,ticket);
}
void PAL_LIFE_CALL pal_display_done_native(unsigned long ticket,unsigned long delivered)
{
    (void)pal_display_post_finish(&pal_post_probe_state()->post,ticket,delivered!=0);
}
