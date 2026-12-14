/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_observe_query.h"
#include <stddef.h>

#ifdef __WATCOMC__
typedef char pal_obs_layout[(sizeof(PAL_Observe)==340 &&
    sizeof(PAL_ObserveQuery)==484 && offsetof(PAL_ObserveQuery,epoch)==340 &&
    sizeof(PAL_ObserveNote)==16 && offsetof(PAL_ObserveQuery,notes)==356)?1:-1];
typedef char pal_obs_frame[(sizeof(PAL_QueryFrame)==32 &&
    offsetof(PAL_QueryFrame,eax)==28 && offsetof(PAL_QueryFrame,ebx)==16 &&
    offsetof(PAL_QueryFrame,ecx)==24 && offsetof(PAL_QueryFrame,edx)==20 &&
    offsetof(PAL_QueryFrame,esi)==4 && offsetof(PAL_QueryFrame,edi)==0)?1:-1];
#endif

static void note(PAL_ObserveQuery *q,unsigned long tag,unsigned reason,
                 unsigned long gen,unsigned long h)
{
    PAL_ObserveNote *n;
    if(q->notes_total==0xffffffffUL) return; /* epoch already saturated */
    n=&q->notes[q->notes_total%PAL_O_NOTE_SLOTS];
    n->tag=tag|((unsigned long)reason<<PAL_O_NOTE_REASON_SHIFT);
    n->generation=gen;
    n->handle=h;
    n->epoch=q->epoch;
    ++q->notes_total;
}

int PAL_LIFE_CALL pal_observe_query_control(PAL_ObserveQuery *q,
                         unsigned long msg,unsigned long h,unsigned long queried)
{
    unsigned long seen,missed,gen=0,tag;
    unsigned stage=0,suspended=0,reason=0;
    int ok,atypical=0;
    const PAL_ObserveSlot *s;
    if(!q) return PAL_Q_OK;
    seen=q->obs.seen;
    missed=q->obs.missed;
    tag=msg&0xffUL;
    /* Take scalar identity/stage evidence before mutation, never retain
     * a registry pointer across a destroy. Only VM-specific messages
     * have EBX identity; ignore unrelated control-register contents. */
    if(msg==PAL_VM_SYS_VM_INIT || msg==PAL_VM_SYS_VM_TERMINATE ||
       (msg>=PAL_VM_CREATE && msg<=PAL_VM_RESUME)) {
        s=pal_vm_observe_find(&q->obs,h);
        if(s) {
            gen=s->vm.ref.generation;
            stage=(unsigned)s->stage;
            suspended=s->suspended!=0;
            if(&s->vm==q->obs.registry.system) tag|=PAL_O_NOTE_SYSTEM;
        }
        if(s && (msg==PAL_VM_SUSPEND || msg==PAL_VM_RESUME))
            atypical=stage!=PAL_OBS_INITIALIZED ||
                      (msg==PAL_VM_SUSPEND && suspended);
    } else if(msg!=PAL_VM_DEVICE_INIT) h=0;
    tag|=(unsigned long)stage<<PAL_O_NOTE_STAGE_SHIFT;
    if(suspended) tag|=PAL_O_NOTE_SUSPENDED;
    /* h is used above only for messages with documented EBX identity;
     * the core ignores it for other messages. */
    ok=pal_vm_observe_control(&q->obs,msg,h,queried);
    if((msg<PAL_VM_SET_DEVICE_FOCUS || q->obs.seen!=seen) &&
       q->epoch<0xffffUL) ++q->epoch;
    if(!ok) reason=q->obs.missed!=missed?PAL_O_NOTE_MISSED:PAL_O_NOTE_REFUSED;
    else if(atypical) {
        reason=PAL_O_NOTE_SCHEDULE;
        if(q->schedule_notes<0xffffffffUL) ++q->schedule_notes;
    }
    if(reason) note(q,tag,reason,gen,h);
    /* Observe even bootstrap refusal: the DOS report can expose it.
     * Never fail a VM creation/termination for diagnostic loss.
     * Request exactly one installation, only in Device_Init. */
    if(msg==PAL_VM_DEVICE_INIT && !q->install_requested) {
        q->install_requested=1;
        return PAL_Q_INSTALL;
    }
    return PAL_Q_OK;
}

static unsigned low(unsigned long n)
{
    return (unsigned)(n&0xffffUL);
}
static void put(unsigned long *v,unsigned x)
{
    *v=(*v&~0xffffUL)|(unsigned long)(x&0xffffu);
}
static unsigned clamp(unsigned long n)
{
    return n>0xffffUL?0xffffu:low(n);
}
static unsigned flags(const PAL_Observe *o,const PAL_ObserveSlot *s)
{
    unsigned f=0,i;
    const PAL_ObserveSlot *sys=o->registry.system?
        pal_vm_observe_find(o,o->registry.system->ref.handle):NULL;
    if(sys && sys->stage==PAL_OBS_INITIALIZED) f|=PAL_O_SYSTEM;
    if(s && &s->vm!=o->registry.system &&
       s->stage==PAL_OBS_INITIALIZED && !s->suspended) f|=PAL_O_GUEST;
    if(o->owner.phase==RG_VIDEO_IDLE && !o->owner.current &&
       !o->unexpected_hardware) {
        f|=PAL_O_NO_GRANTS;
        for(i=0;i<PAL_OBSERVE_SLOTS;++i) {
            const PAL_ObserveSlot *p=&o->slots[i];
            if(p->context.saved || p->vm.state==RG_VM_RUNNABLE ||
               p->vm.state==RG_VM_SUSPENDED) f&=~PAL_O_NO_GRANTS;
        }
    }
    if(o->closing) f|=PAL_O_CLOSING;
    if(o->created>0xffffUL || o->initialized>0xffffUL ||
       o->stopped>0xffffUL || o->destroyed>0xffffUL ||
       o->terminations>0xffffUL || o->missed>0xffffUL ||
       o->refused>0xffffUL || o->unexpected_hardware>0xffffUL ||
       o->suspends>0xffffUL || o->resumes>0xffffUL) f|=PAL_O_OVERFLOW;
    return f;
}

int PAL_LIFE_CALL pal_observe_query_reply(const PAL_ObserveQuery *q,
                         unsigned long h,PAL_QueryFrame *f)
{
    const PAL_Observe *o;
    const PAL_ObserveSlot *s;
    unsigned bank,a=0,b=0,c=0,i;
    unsigned long gen=0,handle=0;
    if(!q || !f || !q->install_requested ||
       low(f->eax)!=PAL_O_AX || low(f->ebx)!=PAL_O_BX ||
       low(f->ecx)!=PAL_O_CX || low(f->edx)!=PAL_O_DX ||
       low(f->esi)!=PAL_O_VERSION) return 0;
    bank=low(f->edi);
    if(bank<PAL_O_BANK || bank>=PAL_O_BANK+PAL_O_BANKS) return 0;
    bank-=PAL_O_BANK;
    o=&q->obs;
    s=pal_vm_observe_find(o,h);
    if(s) {
        gen=s->vm.ref.generation;
        handle=s->vm.ref.handle;
    }
    /* Preference for direct branches over static jump-table data;
     * no initialized globals and no pointer supplied by the caller. */
    if(bank==0) {
        a=flags(o,s);
        if(q->epoch>=0xffffUL || q->notes_total>0xffffUL ||
           q->schedule_notes>0xffffUL) a|=PAL_O_OVERFLOW;
        b=low(o->seen); c=low(o->seen>>16);
    } else if(bank==1) {
        a=clamp(o->created); b=clamp(o->initialized); c=clamp(o->stopped);
    } else if(bank==2) {
        a=clamp(o->destroyed); b=clamp(o->terminations);
        for(i=0;i<PAL_OBSERVE_SLOTS;++i)
            if(o->slots[i].stage!=PAL_OBS_EMPTY &&
               &o->slots[i].vm!=o->registry.system) ++c;
    } else if(bank==3) {
        a=low(gen); b=low(gen>>16); c=s?(unsigned)s->stage:0;
    } else if(bank==4) {
        a=clamp(o->missed); b=clamp(o->refused); c=clamp(o->unexpected_hardware);
    } else if(bank==5) {
        a=low(handle); b=low(handle>>16); c=clamp(o->suspends);
    } else if(bank==6) {
        a=low(o->registry.last_generation); b=low(o->registry.last_generation>>16);
        c=clamp(o->resumes);
    } else if(bank==7) {
        a=clamp(q->schedule_notes); b=clamp(q->notes_total);
        c=q->notes_total>PAL_O_NOTE_SLOTS?PAL_O_NOTE_SLOTS:low(q->notes_total);
    } else {
        unsigned stored=q->notes_total>PAL_O_NOTE_SLOTS?
                        PAL_O_NOTE_SLOTS:low(q->notes_total);
        unsigned index=(bank-PAL_O_NOTE_FIRST)/2;
        if(index<stored) {
            const PAL_ObserveNote *n=&q->notes[
                (q->notes_total-stored+index)%PAL_O_NOTE_SLOTS];
            if((bank-PAL_O_NOTE_FIRST)%2==0) {
                a=low(n->tag); b=low(n->generation); c=low(n->generation>>16);
            } else {
                a=low(n->handle); b=low(n->handle>>16); c=low(n->epoch);
            }
        }
    }
    put(&f->eax,PAL_O_REPLY); put(&f->ebx,PAL_O_VERSION);
    put(&f->ecx,low(q->epoch)); put(&f->edx,a); put(&f->esi,b); put(&f->edi,c);
    return 1;
}
