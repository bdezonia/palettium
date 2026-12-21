/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_post_probe.h"
#include "pal_vm_events.h"
#if defined(__WATCOMC__) && defined(__386__)
typedef char ProbeSize[sizeof(PAL_PostProbe)==32 ? 1 : -1];
#endif

int PAL_LIFE_CALL pal_post_probe_control(PAL_PostProbe *p,unsigned long msg,
                                         unsigned long vm,unsigned long system)
{
    if(msg==PAL_VM_DEVICE_INIT) {
        if(!system || vm!=system || p->system) return PAL_Q_FAIL;
        p->system=system;
        return PAL_Q_INSTALL;
    }
    if(msg==PAL_VM_SYS_VM_TERMINATE || msg==PAL_VM_SYSTEM_EXIT ||
       msg==PAL_VM_SYS_CRITICAL_EXIT) p->closed=1;
    if(p->closed || (vm==p->post.guest && (msg==PAL_VM_TERMINATE ||
       msg==PAL_VM_NOT_EXECUTABLE || msg==PAL_VM_DESTROY || msg==PAL_VM_SUSPEND))) {
        p->post.stage=PAL_POST_IDLE;
        p->post.ticket=0;
        p->post.guest=0;
    }
    return PAL_Q_OK;
}

static void low(unsigned long *reg,unsigned long value)
{
    *reg=(*reg&0xffff0000UL)|(value&0xffffUL);
}

int PAL_LIFE_CALL pal_post_probe_reply(PAL_PostProbe *p,unsigned long vm,PAL_QueryFrame *f)
{
    unsigned op=(unsigned)(f->edi&0xffffUL),stage=PAL_POST_REFUSED;
    unsigned long ticket=0;
    if((f->eax&0xffffUL)!=PAL_POST_AX || (f->ebx&0xffffUL)!=PAL_POST_BX ||
       (f->ecx&0xffffUL)!=PAL_POST_CX || (f->edx&0xffffUL)!=PAL_POST_DX ||
       (f->esi&0xffffUL)!=PAL_POST_VERSION || (op!=PAL_POST_START && op!=PAL_POST_STATUS))
        return 0;
    if(!p->closed && p->system && vm && vm!=p->system) {
        if(op==PAL_POST_START) {
            if(p->sequence!=0xffffffffUL && p->post.stage!=PAL_POST_QUEUED &&
               p->post.stage!=PAL_POST_SENT &&
               pal_display_post_start(&p->post,p->system,vm,++p->sequence,0))
                ticket=p->sequence;
        } else if(vm==p->post.guest) ticket=p->post.ticket;
        if(ticket) stage=(unsigned)p->post.stage;
    }
    low(&f->eax,PAL_POST_REPLY); low(&f->ebx,PAL_POST_VERSION);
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
