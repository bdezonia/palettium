/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_runtime.h"
#include <string.h>
#include "pal_update_poll.h"
#include "pal_vm_timer.h"

/* Other providers supply their own serialized entry scope. Protect only
 * the native deadline transaction, never the frame read or shell call. */
static unsigned long deadline_lock(PAL_VddSession *s)
{
    return s->config.updates==&pal_vdd_vm_updates?pal_poll_lock():0;
}
static void deadline_unlock(PAL_VddSession *s,unsigned long flags)
{
    if(s->config.updates==&pal_vdd_vm_updates) pal_poll_unlock(flags);
}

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
    int ok=1;
    unsigned long flags=deadline_lock(s);
    if(s->config.ordinary_ms && eligible(s,g) && !g->update_ticket &&
       !g->checking_ticket && !g->display_ticket)
        ok=arm_check(s,g,s->config.ordinary_ms,0);
    deadline_unlock(s,flags);
    return ok;
}

int pal_win31_vdd_update_hint(PAL_VddSession *s,RG_VideoVmRef ref)
{
    unsigned long flags=deadline_lock(s);
    PAL_VddGuestRecord *g=pal_win31_vdd_session_find(s,ref);
    int ok=eligible(s,g);
    if(ok && !g->checking_ticket && !g->polls_left && !(s->config.ordinary_ms && g->display_ticket))
        ok=arm_check(s,g,5,1);
    deadline_unlock(s,flags);
    return ok;
}

/* Lifecycle invalidation also retires any unacknowledged display frame. */
void pal_win31_vdd_update_cancel(PAL_VddSession *s,PAL_VddGuestRecord *g)
{
    unsigned long flags=deadline_lock(s);
    cancel_timer(s,g);
    g->checking_ticket=0;
    g->display_ticket=0;
    g->post.stage=PAL_POST_IDLE;
    g->acknowledged=0;
    g->acknowledged_ticket=0;
    deadline_unlock(s,flags);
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
    if(delivered) {
        g->acknowledged=target(g)+1;
        g->acknowledged_ticket=ticket;
    }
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
    if(g->checking_ticket!=ticket) return 0;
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
    unsigned long flags=deadline_lock(s);
    if(g->checking_ticket!=ticket) {
        deadline_unlock(s,flags);
        return 0;
    }
    g->checking_ticket=0;
    deadline_unlock(s,flags);
    /* Failed reads and refused submissions retain the acknowledged image.
     * A live delivery owns its frozen frame and resumes on completion. */
    return pal_win31_vdd_update_ordinary(s,g) && ok;
}

int pal_win31_vdd_update_timeout(PAL_VddSession *s,RG_VideoVmRef ref,unsigned long ticket)
{
    unsigned long flags=deadline_lock(s);
    PAL_VddGuestRecord *g=pal_win31_vdd_session_find(s,ref);
    int check=0;
    if(g && ticket && ticket==g->update_ticket) {
        retire(g);
        check=eligible(s,g);
        if(check) g->checking_ticket=ticket;
    }
    deadline_unlock(s,flags);
    return !check || run_check(s,g,ticket,0);
}

int pal_win31_vdd_update_poll(PAL_VddSession *s,RG_VideoVmRef ref,unsigned ah)
{
    PAL_VddGuestRecord *g;
    unsigned long ticket=0,flags;
    int retry=0;
    if(ah!=1 && ah!=0x11) return 1;
    flags=deadline_lock(s);
    g=pal_win31_vdd_session_find(s,ref);
    if(eligible(s,g) && pal_vdd_sched_current()==ref.handle) {
        if(!g->update_ticket) retry=1;
        else if(pal_update_poll_due(&g->polls_left,ah)) {
            ticket=g->update_ticket;
            g->checking_ticket=ticket;
            cancel_timer(s,g);
        }
    }
    deadline_unlock(s,flags);
    if(retry) return pal_win31_vdd_update_ordinary(s,g);
    return !ticket || run_check(s,g,ticket,1);
}

void pal_win31_vdd_session_close_updates(PAL_VddSession *s)
{
    unsigned i;
    s->closing=1;
    for(i=0;i<s->config.count;++i)
        pal_win31_vdd_update_cancel(s,&s->config.records[i]);
}

/* Accept a sent update or the last successful paint for a repaint.
 * A queued replacement cannot displace the previous successful frame.
 * No borrowed pointer escapes and reading never completes a post. */
int pal_win31_vdd_text_slice(PAL_VddSession *s,RG_VideoVmRef ref,
                            unsigned long ticket,unsigned offset,unsigned count,rg_u8 *out)
{
    PAL_VddGuestRecord *g;
    unsigned index;
    if(!s || !s->runtime || !ticket || !out || !count ||
       offset>=sizeof(PAL_VddTextFrame) || count>sizeof(PAL_VddTextFrame)-offset) return 0;
    g=pal_win31_vdd_session_find(s,ref);
    if(!eligible(s,g) || !g->critical || !g->text || g->acknowledged>2 ||
       rg_video_map_guest(&s->runtime->map,ref)!=&g->storage.slot ||
       out==(rg_u8 *)&g->text->frame[0] || out==(rg_u8 *)&g->text->frame[1]) return 0;
    if(g->acknowledged && ticket==g->acknowledged_ticket)
        index=g->acknowledged-1;
    else if(g->display_ticket==ticket && g->post.stage==PAL_POST_SENT &&
            g->post.ticket==ticket && g->post.guest==ref.handle &&
            g->post.system==s->runtime->native.system)
        index=target(g);
    else return 0;
    memcpy(out,(const rg_u8 *)&g->text->frame[index]+offset,count);
    return 1;
}

int pal_win31_vdd_copy_text(PAL_VddSession *s,RG_VideoVmRef ref,
                            unsigned long ticket,PAL_VddTextFrame *out)
{
    return pal_win31_vdd_text_slice(s,ref,ticket,0,sizeof(*out),(rg_u8 *)out);
}
