/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_runtime.h"
#include <string.h>
#include "pal_update_poll.h"

static int eligible(const PAL_VddSession *s,const PAL_VddGuestRecord *g)
{
    return g && !s->closing && !s->runtime->failed && g->initialized &&
           !g->terminating && g->storage.entry.state==RG_VM_RUNNABLE &&
           g->presentation==PAL_VDD_WINDOWED && s->config.updates;
}

static void retire(PAL_VddGuestRecord *g)
{
    g->update_ticket=g->update_timer=0;
    g->polls_left=0;
}

static void cancel_timer(PAL_VddSession *s,PAL_VddGuestRecord *g)
{
    unsigned long timer=g->update_timer;
    if(!timer) return;
    retire(g);
    s->config.updates->cancel(s->config.cookie,timer);
}

/* A normal timeout has zero keyboard polls left. Only an early check
 * responds to INT 16h. Tickets distinguish delayed callbacks across both. */
static int arm_check(PAL_VddSession *s,PAL_VddGuestRecord *g,unsigned ms,int early)
{
    unsigned long ticket,timer;
    if(s->last_update_ticket==0xffffffffUL) return 0;
    ticket=++s->last_update_ticket;
    timer=s->config.updates->arm(s->config.cookie,g->storage.entry.ref,ticket,ms);
    if(!timer) return 0;
    /* When replacing a normal timer, obtain its replacement first. A failed
     * arm leaves the normal deadline live. Provider serializes publication. */
    cancel_timer(s,g);
    g->update_timer=timer;
    g->polls_left=early?PAL_UPDATE_POLLS:0;
    g->update_ticket=ticket;
    return 1;
}

int pal_win31_vdd_update_ordinary(PAL_VddSession *s,PAL_VddGuestRecord *g)
{
    if(!s->config.ordinary_ms || !eligible(s,g) ||
       g->update_ticket || g->display_ticket) return 1;
    return arm_check(s,g,s->config.ordinary_ms,0);
}

int pal_win31_vdd_update_hint(PAL_VddSession *s,RG_VideoVmRef ref)
{
    PAL_VddGuestRecord *g=pal_win31_vdd_session_find(s,ref);
    if(!eligible(s,g)) return 0;
    if(g->polls_left || (s->config.ordinary_ms && g->display_ticket)) return 1;
    return arm_check(s,g,5,1);
}

/* Lifecycle invalidation also retires any unacknowledged display frame. */
void pal_win31_vdd_update_cancel(PAL_VddSession *s,PAL_VddGuestRecord *g)
{
    cancel_timer(s,g);
    g->display_ticket=0;
    g->post.stage=PAL_POST_IDLE;
    g->acknowledged=0;
}

static unsigned target(const PAL_VddGuestRecord *g)
{
    return g->acknowledged==1?1u:0u;
}

int pal_win31_vdd_display_complete(PAL_VddSession *s,RG_VideoVmRef ref,
                                   unsigned long ticket,int delivered)
{
    PAL_VddGuestRecord *g=pal_win31_vdd_session_find(s,ref);
    if(!ticket || !g || g->display_ticket!=ticket) return 0;
    if(delivered) g->acknowledged=target(g)+1;
    g->display_ticket=0;
    g->post.stage=PAL_POST_IDLE;
    return pal_win31_vdd_update_ordinary(s,g);
}

static int check_frame(PAL_VddSession *s,PAL_VddGuestRecord *g,unsigned long ticket,int boosted)
{
    RG_VideoVmRef ref=g->storage.entry.ref;
    PAL_VddTextFrame *frame;
    if(g->display_ticket) return 1; /* ordinary polling resumes after completion */
    if(!g->text) return 0;
    frame=&g->text->frame[target(g)];
    if(!pal_win31_vdd_capture_text(s,g,frame)) return 0;
    if(g->acknowledged &&
       !memcmp(frame,&g->text->frame[g->acknowledged-1],sizeof(*frame)))
        return s->config.updates->check(s->config.cookie,ref,boosted,0,0);
    g->display_ticket=ticket;
    if(!s->config.updates->check(s->config.cookie,ref,boosted,frame,ticket)) {
        if(g->display_ticket==ticket) {
            g->display_ticket=0;
            g->post.stage=PAL_POST_IDLE;
        }
        return 0;
    }
    return 1;
}

static int run_check(PAL_VddSession *s,PAL_VddGuestRecord *g,unsigned long ticket,int boosted)
{
    int ok=check_frame(s,g,ticket,boosted);
    /* Failed reads and refused submissions retain the acknowledged image.
     * A live delivery owns its frozen frame and resumes on completion. */
    return pal_win31_vdd_update_ordinary(s,g) && ok;
}

int pal_win31_vdd_update_timeout(PAL_VddSession *s,RG_VideoVmRef ref,unsigned long ticket)
{
    PAL_VddGuestRecord *g=pal_win31_vdd_session_find(s,ref);
    if(!g || !ticket || ticket!=g->update_ticket) return 1;
    /* The VMM already consumed this timer. A later poll or stale delivery
     * must not consume a new check even if the timer handle is recycled. */
    retire(g);
    if(!eligible(s,g)) return 1;
    return run_check(s,g,ticket,0);
}

int pal_win31_vdd_update_poll(PAL_VddSession *s,RG_VideoVmRef ref,unsigned ah)
{
    PAL_VddGuestRecord *g;
    unsigned long ticket;
    if(ah!=1 && ah!=0x11) return 1;
    g=pal_win31_vdd_session_find(s,ref);
    if(!eligible(s,g) || pal_vdd_sched_current()!=ref.handle) return 1;
    /* Retry an unavailable ordinary timer on the next eligible input. */
    if(!g->update_ticket) return pal_win31_vdd_update_ordinary(s,g);
    if(!pal_update_poll_due(&g->polls_left,ah)) return 1;
    ticket=g->update_ticket;
    cancel_timer(s,g);
    return run_check(s,g,ticket,1);
}

void pal_win31_vdd_session_close_updates(PAL_VddSession *s)
{
    unsigned i;
    s->closing=1;
    for(i=0;i<s->config.count;++i)
        pal_win31_vdd_update_cancel(s,&s->config.records[i]);
}
