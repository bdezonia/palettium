/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_public.h"
#include "pal_vm_timer.h"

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

static PAL_VddSession *native_session(void)
{
    PAL_Win31VddRuntime *r=pal_vdd_public_context.runtime;
    if(!r || !r->booted || r->failed || r->session.runtime!=r ||
       r->session.closing || r->session.config.updates!=&pal_vdd_vm_updates) return 0;
    return &r->session;
}

static unsigned long vm_arm(void *cookie,RG_VideoVmRef ref,unsigned long ticket,unsigned ms)
{
    PAL_VddSession *s=native_session();
    (void)cookie;
    if(!s || !ms || !ticket || !pal_win31_vdd_session_find(s,ref)) return 0;
    return pal_timer_arm(ref.handle,ticket,ms);
}
static void vm_cancel(void *cookie,unsigned long handle)
{
    (void)cookie;
    pal_timer_cancel(handle);
}
static int vm_check(void *cookie,RG_VideoVmRef ref,int boosted,
                    const PAL_VddTextFrame *frame,unsigned long ticket)
{
    PAL_VddSession *s=native_session();
    (void)cookie;
    if(!s) return 0;
    if(!frame) return !ticket;
    return pal_win31_vdd_queue_frame(s,ref,ticket,boosted);
}

const PAL_VddUpdateOps pal_vdd_vm_updates={vm_arm,vm_cancel,vm_check};

void PAL_LIFE_CALL pal_timer_expired(unsigned long ticket,unsigned long vm)
{
    PAL_VddSession *s=native_session();
    const RG_VideoVm *v;
    if(s && ticket && (v=rg_video_vm_find(&s->runtime->registry,vm)))
        (void)pal_win31_vdd_update_timeout(s,v->ref,ticket);
}
void PAL_LIFE_CALL pal_poll_observe(unsigned long vm,unsigned ah)
{
    PAL_VddSession *s;
    const RG_VideoVm *v;
    if(ah!=1 && ah!=0x11) return;
    s=native_session();
    if(s && (v=rg_video_vm_find(&s->runtime->registry,vm)))
        (void)pal_win31_vdd_update_poll(s,v->ref,ah);
}
