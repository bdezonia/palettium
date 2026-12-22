/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_display_post.h"

int pal_display_post_prepare(PAL_DisplayPost *p,unsigned long system,unsigned long guest,
                           unsigned long ticket,int boosted)
{
    if(!p || !system || !guest || system==guest || !ticket ||
       p->stage==PAL_POST_QUEUED || p->stage==PAL_POST_SENT) return 0;
    p->system=system;
    p->guest=guest;
    p->ticket=ticket;
    p->boost=boosted?0x200000UL:0UL;
    p->stage=PAL_POST_QUEUED;
    return 1;
}

int pal_display_post_start(PAL_DisplayPost *p,unsigned long system,unsigned long guest,
                           unsigned long ticket,int boosted)
{
    if(!pal_display_post_prepare(p,system,guest,ticket,boosted)) return 0;
    pal_display_queue(system,ticket);
    return 1;
}

void pal_display_post_event(PAL_DisplayPost *p,unsigned long current,unsigned long ticket)
{
    if(!p || !ticket || p->ticket!=ticket || p->stage!=PAL_POST_QUEUED) return;
    if(p->system!=current) {
        p->stage=PAL_POST_FAILED;
        return;
    }
    p->stage=PAL_POST_SENT;
    if(!pal_display_send(p->guest,ticket,p->boost))
        (void)pal_display_post_finish(p,ticket,0);
}

int pal_display_post_finish(PAL_DisplayPost *p,unsigned long ticket,int delivered)
{
    if(!p || !ticket || ticket!=p->ticket || p->stage!=PAL_POST_SENT) return 0;
    p->stage=delivered?PAL_POST_DONE:PAL_POST_FAILED;
    return 1;
}
