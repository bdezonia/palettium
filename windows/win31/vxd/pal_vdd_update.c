/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_runtime.h"

static int eligible(const PAL_VddSession *s,const PAL_VddGuestRecord *g)
{
    return g && !s->closing && !s->runtime->failed && g->initialized &&
           !g->terminating && g->storage.entry.state==RG_VM_RUNNABLE &&
           g->presentation==PAL_VDD_WINDOWED && s->config.updates;
}

int pal_win31_vdd_update_hint(PAL_VddSession *s,RG_VideoVmRef ref)
{
    PAL_VddGuestRecord *g=pal_win31_vdd_session_find(s,ref);
    unsigned long ticket,timer;
    if(!eligible(s,g)) return 0;
    if(g->update_ticket) return 1; /* Keep both deadline and poll count. */
    if(s->last_update_ticket==0xffffffffUL) return 0;
    ticket=++s->last_update_ticket;
    timer=s->config.updates->arm(s->config.cookie,ref,ticket,5);
    if(!timer) return 0;
    g->update_timer=timer;
    g->polls_left=4;
    g->update_ticket=ticket;
    return 1;
}

static void retire(PAL_VddGuestRecord *g)
{
    g->update_ticket=g->update_timer=0;
    g->polls_left=0;
}

void pal_win31_vdd_update_cancel(PAL_VddSession *s,PAL_VddGuestRecord *g)
{
    unsigned long timer=g->update_timer;
    if(!timer) return;
    retire(g);
    s->config.updates->cancel(s->config.cookie,timer);
}

int pal_win31_vdd_update_timeout(PAL_VddSession *s,RG_VideoVmRef ref,unsigned long ticket)
{
    PAL_VddGuestRecord *g=pal_win31_vdd_session_find(s,ref);
    if(!g || !ticket || ticket!=g->update_ticket) return 1;
    /* The VMM already consumed this timer. A later poll or stale delivery
     * must not consume a new check even if the timer handle is recycled. */
    retire(g);
    if(!eligible(s,g)) return 1;
    return s->config.updates->check(s->config.cookie,ref,0);
}

int pal_win31_vdd_update_poll(PAL_VddSession *s,RG_VideoVmRef ref,unsigned ah)
{
    PAL_VddGuestRecord *g;
    if(ah!=1 && ah!=0x11) return 1;
    g=pal_win31_vdd_session_find(s,ref);
    if(!eligible(s,g) || !g->update_ticket) return 1;
    if(pal_vdd_sched_current()!=ref.handle) return 1;
    if(--g->polls_left) return 1;
    pal_win31_vdd_update_cancel(s,g);
    return s->config.updates->check(s->config.cookie,ref,1);
}

void pal_win31_vdd_session_close_updates(PAL_VddSession *s)
{
    unsigned i;
    s->closing=1;
    for(i=0;i<s->config.count;++i)
        pal_win31_vdd_update_cancel(s,&s->config.records[i]);
}
