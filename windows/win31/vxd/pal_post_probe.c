/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_post_probe.h"
#include "pal_vm_events.h"
#include "pal_update_poll.h"
#if defined(__WATCOMC__) && defined(__386__)
typedef char ProbeSize[sizeof(PAL_PostProbe)==544 ? 1 : -1];
#endif

/* Page-table metadata helpers. No native addresses leave the VxD. */
static unsigned long high_alias(unsigned long vm)
{
    unsigned long high;
    if(!vm || (vm&3UL) || vm>0xfffffff8UL) return 0;
    high=pal_bda_high(vm);
    if(high<0x100000UL || high>0xffefffffUL || (high&4095UL)) return 0;
    return high;
}

typedef struct PageSample {
    unsigned long base,pte;
    unsigned state;
} PageSample;

static void sample_page(PageSample *page,unsigned long vm)
{
    /* A zero vm denotes the current low alias, never a VMCB. */
    page->base=vm?high_alias(vm):0;
    page->pte=0xffffffffUL;
    if(vm && !page->base) page->state=PAL_PAGE_INVALID;
    else if(!pal_bda_pte(page->base,&page->pte) || page->pte==0xffffffffUL)
        page->state=PAL_PAGE_FAILED;
    else if(!(page->pte&1UL))
        page->state=page->pte?PAL_PAGE_ABSENT:PAL_PAGE_ZERO;
    else {
        page->state=(page->pte&2UL)?PAL_PAGE_RW:PAL_PAGE_RO;
        page->pte&=0xfffff007UL;
    }
}

static void verify_page(PageSample *first,unsigned long vm)
{
    PageSample next;
    sample_page(&next,vm);
    if(first->base!=next.base || first->state!=next.state || first->pte!=next.pte)
        first->state=PAL_PAGE_CHANGED;
}

static int present(unsigned state)
{
    return state==PAL_PAGE_RW || state==PAL_PAGE_RO;
}

static int same_frame(const PageSample *a,const PageSample *b)
{
    return present(a->state) && present(b->state) &&
           (a->pte&0xfffff000UL)==(b->pte&0xfffff000UL);
}

static void capture_reference(PAL_PostProbe *p)
{
    PageSample sys,low;
    unsigned long base;
    if(p->reference || p->closed || !p->system) return;
    p->reference=PAL_REF_CONTEXT;
    if(pal_bda_reentry() || pal_bda_current()!=p->system) return;
    base=high_alias(p->system);
    if(!base) { p->reference=PAL_REF_ALIAS; return; }
    p->system_base=base;
    sample_page(&sys,p->system);
    sample_page(&low,0);
    verify_page(&sys,p->system);
    verify_page(&low,0);
    if(pal_bda_current()!=p->system || sys.base!=base ||
       !same_frame(&sys,&low) || sys.pte!=low.pte) {
        p->reference=PAL_REF_SETUP_FAILED;
        return;
    }
    p->system_pte=sys.pte;
    p->reference=PAL_REF_OK;
}

/* Compare bit patterns only. The VMM instance switch at F670h clears
 * access bits, while the descriptor path at EFA3h encodes a software tag.
 * Neither observation grants permission to access an absent page. */
static unsigned sample_bda(PAL_PostProbe *p,unsigned long guest,unsigned *ref)
{
    unsigned long system=p->system;
    PageSample sys,dos,low;
    unsigned long current;
    unsigned result;
    *ref=0;
    if(pal_bda_reentry()) return PAL_REENTERED;
    current=pal_bda_current();
    sample_page(&sys,system);
    sample_page(&dos,guest);
    sample_page(&low,0);
    verify_page(&sys,system);
    verify_page(&dos,guest);
    verify_page(&low,0);
    if(sys.state==PAL_PAGE_ABSENT) {
        if(!(sys.pte&7UL)) *ref|=PAL_ACCESS_CLEAR;
        if((sys.pte&0xe00UL)==0xa00UL) *ref|=PAL_DESCRIPTOR_TAG;
        if(p->reference==PAL_REF_OK && sys.base==p->system_base &&
           (sys.pte&0xfffff000UL)==(p->system_pte&0xfffff000UL))
            *ref|=PAL_START_BITS;
        if(present(dos.state) && (sys.pte&0xfffff000UL)==(dos.pte&0xfffff000UL))
            *ref|=PAL_GUEST_BITS;
    }
    result=sys.state|(dos.state<<PAL_GUEST_SHIFT)|(low.state<<PAL_LOW_SHIFT);
    if(!current || current!=pal_bda_current()) result|=PAL_CONTEXT_CHANGED;
    else if(current==system) result|=PAL_CURRENT_SYSTEM;
    else if(current==guest) result|=PAL_CURRENT_GUEST;
    if(same_frame(&sys,&dos)) result|=PAL_SAME_HIGH;
    if(same_frame(&sys,&low)) result|=PAL_LOW_SYSTEM;
    if(same_frame(&dos,&low)) result|=PAL_LOW_GUEST;
    return result;
}

static unsigned legacy_bda(unsigned sample)
{
    unsigned sys=sample&7u,guest=(sample>>PAL_GUEST_SHIFT)&7u;
    if(!sample) return PAL_BDA_MISSING;
    if(sample&PAL_REENTERED) return PAL_BDA_REENTRY;
    if(sys==PAL_PAGE_INVALID || guest==PAL_PAGE_INVALID) return PAL_BDA_BAD_HIGH;
    if(sys==PAL_PAGE_FAILED || guest==PAL_PAGE_FAILED) return PAL_BDA_PTE_FAILED;
    if(sys==PAL_PAGE_CHANGED || guest==PAL_PAGE_CHANGED) return PAL_BDA_CHANGED;
    if(!present(sys) || !present(guest)) return PAL_BDA_ABSENT;
    if(guest==PAL_PAGE_RO) return PAL_BDA_READ_ONLY;
    return (sample&PAL_SAME_HIGH)?PAL_BDA_SHARED:PAL_BDA_PRIVATE;
}

/* Only the current VM's validated high alias is read. The DOS program
 * owns the temporary marker. The VxD never writes BIOS memory. */
static unsigned cursor_sample(PAL_PostProbe *p,unsigned long vm,unsigned char *high)
{
    unsigned ref=0,value,i;
    unsigned long base;
    if(!vm || vm==p->system || p->closed || p->reference!=PAL_REF_OK ||
       sample_bda(p,vm,&ref)!=0x244cu || ref!=7u) return 0;
    base=high_alias(vm);
    if(!base || base==p->system_base || pal_bda_current()!=vm) return 0;
    {
        PageSample view;
        sample_page(&view,vm);
        if(view.base!=base || view.state!=PAL_PAGE_RW ||
           (view.pte&7UL)!=7UL ||
           ((view.pte^p->system_pte)&0xfffff000UL) ||
           pal_bda_current()!=vm) return 0;
    }
#ifdef __WATCOMC__
    value=*(const volatile unsigned short *)(base+0x45eUL);
#else
    value=pal_test_cursor(base+0x45eUL);
#endif
    if(high) {
        for(i=0;i<PAL_BYTES;++i) {
#ifdef __WATCOMC__
            high[i]=*(const volatile unsigned char *)(base+PAL_OFFSET(i));
#else
            high[i]=(unsigned char)pal_test_high(base+PAL_OFFSET(i));
#endif
        }
    }
    if(sample_bda(p,vm,&ref)!=0x244cu || ref!=7u || high_alias(vm)!=base) return 0;
    return 0x10000u|value;
}

/* The inactive A alias is metadata only. Check the actual second
 * inactive VM as well as the system VM, without dereferencing either. */
static unsigned owner_mapping(PAL_PostProbe *p,unsigned long vm)
{
    PageSample a,b;
    unsigned bits=0;
    if(pal_bda_reentry() || pal_bda_current()!=vm) return 0;
    sample_page(&a,p->marker_owner);
    sample_page(&b,vm);
    verify_page(&a,p->marker_owner);
    verify_page(&b,vm);
    if(pal_bda_current()!=vm || a.base==b.base || a.base==p->system_base)
        return 0;
    if(a.state==PAL_PAGE_ABSENT) {
        if(!(a.pte&7UL)) bits|=PAL_ACCESS_CLEAR;
        if((a.pte&0xe00UL)==0xa00UL) bits|=PAL_DESCRIPTOR_TAG;
        if(!((a.pte^p->system_pte)&0xfffff000UL)) bits|=PAL_START_BITS;
        if(present(b.state) && !((a.pte^b.pte)&0xfffff000UL)) bits|=PAL_GUEST_BITS;
    }
    return a.state|(bits<<4);
}

static void track_cursor(PAL_PostProbe *p,unsigned long msg,unsigned long vm)
{
    if(!p->marker_owner) return;
    if(msg==PAL_VM_TERMINATE || msg==PAL_VM_NOT_EXECUTABLE || msg==PAL_VM_DESTROY) {
        if(vm==p->marker_owner) p->marker_owner=0;
        if(vm==p->marker_guest) p->marker_invalid=1;
    } else if(msg==PAL_VM_CREATE) {
        if(p->marker_guest || vm==p->marker_owner) p->marker_invalid=1;
        else p->marker_guest=vm;
    } else if(vm==p->marker_guest && !p->marker_invalid) {
        if(msg==PAL_VM_CRITICAL_INIT) {
            p->owner_critical=owner_mapping(p,vm);
            p->marker_critical=cursor_sample(p,vm,p->critical_high);
        }
        if(msg==PAL_VM_INIT) {
            p->owner_init=owner_mapping(p,vm);
            p->marker_init=cursor_sample(p,vm,p->init_high);
        }
    }
}

static void observe_guest(PAL_PostProbe *p,unsigned long msg,unsigned long vm)
{
    if(!vm || !p->system || vm==p->system || p->closed) return;
    track_cursor(p,msg,vm);
    if(msg==PAL_VM_CREATE) {
        p->bda_guest=vm;
        p->bda_critical=p->bda_init=PAL_BDA_MISSING;
        p->critical_ref=p->init_ref=PAL_REF_NONE;
    } else if(vm==p->bda_guest) {
        if(msg==PAL_VM_CRITICAL_INIT) p->bda_critical=sample_bda(p,vm,&p->critical_ref);
        else if(msg==PAL_VM_INIT) p->bda_init=sample_bda(p,vm,&p->init_ref);
        else if(msg==PAL_VM_TERMINATE || msg==PAL_VM_NOT_EXECUTABLE ||
                msg==PAL_VM_DESTROY) p->bda_guest=0;
    }
}

/* Monotonic lifetime numbers, including when VMM recycles a handle.
 * Never return a raw handle or walk from a departing VM. The only
 * starting point for Get_Next_VM_Handle is the live system VM. */
static unsigned life_id(const PAL_PostProbe *p,unsigned long vm)
{
    unsigned i=p->life_total;
    while(i) {
        --i;
        if((p->life_live&(1u<<i)) && p->life_handle[i]==vm) return i+1;
    }
    return 0;
}

static void life_record(PAL_PostProbe *p,unsigned msg,unsigned long target)
{
    unsigned id,i,count=0,meta=msg,detail=0;
    unsigned long vm,current;
    if(!p->system || !target || p->closed || !p->life_started) return;
    if(p->life_busy || p->life_count>=PAL_TRACE_ROWS) {
        p->life_drop=1; return;
    }
    p->life_busy=1;
    id=life_id(p,target);
    if(msg==PAL_VM_CREATE) {
        if(id) meta|=PAL_TRACE_OVERLAP;
        if(p->life_total>=PAL_TRACE_VMS) {
            p->life_drop=1; p->life_busy=0; return;
        }
        for(i=0;i<p->life_total;++i)
            if(p->life_handle[i]==target) meta|=PAL_TRACE_REUSE;
        p->life_handle[p->life_total++]=target;
        id=p->life_total;
        p->life_live|=1u<<(id-1u);
    }
    if(!id && target!=p->system) meta|=PAL_TRACE_ORPHAN;
    meta|=id<<4;
    if(pal_bda_reentry()) meta|=PAL_TRACE_NESTED;
    else {
        current=pal_bda_current();
        if(current==p->system) meta|=PAL_TRACE_SYSTEM;
        else if(current==target) meta|=PAL_TRACE_TARGET;
        else if(current) meta|=PAL_TRACE_OTHER;
        vm=p->system;
        do {
            unsigned who=life_id(p,vm);
            if(vm==target) detail|=PAL_TRACE_MEMBER;
            if(vm==current) detail|=PAL_TRACE_CURRENT;
            if(who) detail|=1u<<(who-1);
            else if(vm!=p->system) detail|=PAL_TRACE_UNKNOWN;
            ++count;
            vm=pal_life_next(vm);
            if(vm==p->system) { meta|=PAL_TRACE_CLOSED; break; }
        } while(vm && count<16u);
        if(!current || current!=pal_bda_current() || pal_bda_reentry())
            meta|=PAL_TRACE_CHANGED;
        detail|=count<<8;
    }
    p->life_rows[p->life_count][0]=(unsigned short)meta;
    p->life_rows[p->life_count][1]=(unsigned short)detail;
    ++p->life_count;
    if(msg==PAL_VM_DESTROY && id) p->life_live&=~(1u<<(id-1));
    p->life_busy=0;
}

int PAL_LIFE_CALL pal_post_probe_control(PAL_PostProbe *p,unsigned long msg,
                                         unsigned long vm,unsigned long system)
{
    if(msg==PAL_VM_DEVICE_INIT) {
        if(!system || vm!=system || p->system) return PAL_Q_FAIL;
        p->system=system;
        return PAL_Q_INSTALL;
    }
    if(msg==PAL_VM_SYS_VM_INIT && vm==p->system) {
        capture_reference(p);
        p->life_started=1;
        life_record(p,(unsigned)msg,vm);
    } else if(vm!=p->system && msg>=PAL_VM_CREATE && msg<=PAL_VM_RESUME)
        life_record(p,(unsigned)msg,vm);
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
    if(version==PAL_TRACE_VERSION && op>=PAL_TRACE_BEGIN &&
       op<PAL_TRACE_ROW+PAL_TRACE_ROWS) {
        unsigned i=op-PAL_TRACE_ROW;
        low(&f->eax,PAL_POST_REPLY);
        low(&f->ebx,version);
        low(&f->esi,0);
        if(!vm || vm==p->system || p->closed || !p->life_started || p->life_busy ||
           pal_bda_reentry() || pal_bda_current()!=vm) return 1;
        if(op==PAL_TRACE_BEGIN) {
            life_record(p,0,vm);
            low(&f->ecx,p->life_count);
            low(&f->edx,p->life_drop);
            low(&f->edi,p->life_total);
        } else {
            if(i>=p->life_count) return 1;
            low(&f->ecx,p->life_rows[i][0]);
            low(&f->edx,p->life_rows[i][1]);
            low(&f->edi,i);
        }
        low(&f->esi,1);
        return 1;
    }
    if(version==PAL_CURSOR_VERSION && (op==PAL_GUEST_MAPS || op==PAL_OWNER_MAPS)) {
        low(&f->eax,PAL_POST_REPLY);
        low(&f->ebx,version);
        low(&f->esi,0);
        if(vm && vm==p->marker_owner && p->marker_guest && !p->closed &&
           p->marker_guest==p->bda_guest && !p->marker_invalid) {
            low(&f->ecx,op==PAL_GUEST_MAPS?p->bda_critical:p->owner_critical);
            low(&f->edx,op==PAL_GUEST_MAPS?p->bda_init:p->owner_init);
            low(&f->esi,0x100u|(p->critical_ref<<4)|p->init_ref);
        }
        return 1;
    }
    /* Seven bytes, little endian. SI high byte 01 marks a valid sample.
     * A zero-filled BIOS range is not a missing response. */
    if(version==PAL_CURSOR_VERSION && op>=PAL_HIGH_CRITICAL &&
       op<=PAL_HIGH_INIT+16u*(PAL_BLOCKS-1u) &&
       ((op&15u)==8u || (op&15u)==9u)) {
        unsigned first=!(op&1u);
        unsigned offset=((op-PAL_HIGH_CRITICAL)>>4)*7u;
        const unsigned char *b=(first?p->critical_high:p->init_high)+offset;
        low(&f->eax,PAL_POST_REPLY);
        low(&f->ebx,version);
        low(&f->esi,0);
        if(vm && vm==p->marker_owner && p->marker_guest && !p->closed &&
           !p->marker_invalid && (first?p->marker_critical:p->marker_init)) {
            low(&f->ecx,b[0]|(b[1]<<8));
            low(&f->edx,b[2]|(b[3]<<8));
            low(&f->edi,b[4]|(b[5]<<8));
            low(&f->esi,0x100u|b[6]);
        }
        return 1;
    }
    if(version==PAL_CURSOR_VERSION && (op==PAL_CURSOR_ARM || op==PAL_PASSIVE_ARM || op==PAL_CURSOR_END)) {
        unsigned flags=0,after=0;
        if(op!=PAL_CURSOR_END) {
            if(vm && !p->closed && !p->marker_owner && vm==p->bda_guest &&
               pal_bda_current()==vm && !pal_bda_reentry() &&
               (op==PAL_PASSIVE_ARM || cursor_sample(p,vm,0)==(0x10000u|PAL_CURSOR_MARK))) {
                p->owner_critical=p->owner_init=0;
                p->marker_owner=vm;
                p->marker_guest=p->marker_invalid=0;
                p->marker_critical=p->marker_init=0;
                flags=1;
            }
        } else if(vm && vm==p->marker_owner) {
            after=cursor_sample(p,vm,0);
            if(p->marker_guest && !p->marker_invalid) {
                flags=1u|(p->marker_critical?2u:0u)|(p->marker_init?4u:0u);
                low(&f->ecx,p->marker_critical);
                low(&f->edx,p->marker_init);
            }
            if(after) flags|=8u;
            p->marker_owner=0;
        }
        low(&f->eax,PAL_POST_REPLY);
        low(&f->ebx,version);
        low(&f->esi,flags);
        low(&f->edi,after);
        return 1;
    }
    if((version==PAL_BDA_VERSION || version==PAL_BDA_V326 || version==PAL_BDA_V324) && op==PAL_BDA_QUERY) {
        int live=vm && vm==p->bda_guest && !p->closed;
        unsigned critical=live?p->bda_critical:0;
        unsigned init=live?p->bda_init:0;
        unsigned now_ref=PAL_REF_NONE;
        unsigned now=live?sample_bda(p,vm,&now_ref):0;
        if(version==PAL_BDA_VERSION)
            low(&f->esi,live?(p->reference<<12)|(p->critical_ref<<8)|
                            (p->init_ref<<4)|now_ref:0);
        if(version==PAL_BDA_V324) {
            critical=legacy_bda(critical);
            init=legacy_bda(init);
            now=legacy_bda(now);
        }
        low(&f->eax,PAL_POST_REPLY);
        low(&f->ebx,version);
        low(&f->ecx,critical);
        low(&f->edx,init);
        low(&f->edi,now);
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
