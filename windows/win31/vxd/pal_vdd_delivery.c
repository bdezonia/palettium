/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_public.h"

/* Called by a windowed update provider from its changed-frame check.
 * The captured frame stays frozen in the guest record until completion. */
int pal_win31_vdd_queue_frame(PAL_VddSession *s,RG_VideoVmRef ref,unsigned long ticket,int boosted)
{
    PAL_VddGuestRecord *g=pal_win31_vdd_session_find(s,ref);
    if(!g || !ticket || g->display_ticket!=ticket || s->closing ||
       s->runtime->failed || g->terminating || g->presentation!=PAL_VDD_WINDOWED ||
       rg_video_map_guest(&s->runtime->map,ref)!=&g->storage.slot) return 0;
    return pal_display_post_start(&g->post,s->runtime->native.system,ref.handle,ticket,boosted);
}

static PAL_VddGuestRecord *pending(PAL_VddSession *s,unsigned long ticket)
{
    unsigned i;
    for(i=0;ticket && !s->closing && i<s->config.count;++i) {
        PAL_VddGuestRecord *g=&s->config.records[i];
        if(g->display_ticket==ticket && g->post.ticket==ticket &&
           g==pal_win31_vdd_session_find(s,g->storage.entry.ref)) return g;
    }
    return 0;
}

static void complete(PAL_VddSession *s,PAL_VddGuestRecord *g,unsigned long ticket)
{
    if(g->post.stage==PAL_POST_DONE || g->post.stage==PAL_POST_FAILED)
        (void)pal_win31_vdd_display_complete(s,g->storage.entry.ref,ticket,
                                            g->post.stage==PAL_POST_DONE);
}

void PAL_LIFE_CALL pal_display_event_native(unsigned long current,unsigned long ticket)
{
    PAL_Win31VddRuntime *r=pal_vdd_public_context.runtime;
    PAL_VddGuestRecord *g;
    if(!r || !(g=pending(&r->session,ticket))) return;
    if(g->post.stage!=PAL_POST_QUEUED) return;
    if(!r->booted || r->failed || current!=pal_vdd_sched_current() ||
       g->terminating || g->presentation!=PAL_VDD_WINDOWED ||
       rg_video_map_guest(&r->map,g->storage.entry.ref)!=&g->storage.slot)
        g->post.stage=PAL_POST_FAILED;
    else pal_display_post_event(&g->post,current,ticket);
    complete(&r->session,g,ticket);
}

void PAL_LIFE_CALL pal_display_done_native(unsigned long ticket,unsigned long delivered)
{
    PAL_Win31VddRuntime *r=pal_vdd_public_context.runtime;
    PAL_VddGuestRecord *g;
    if(!r || !(g=pending(&r->session,ticket))) return;
    if(pal_display_post_finish(&g->post,ticket,delivered && !r->failed))
        complete(&r->session,g,ticket);
}
