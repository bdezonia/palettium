/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PAL_DISPLAY_POST_H
#define PAL_DISPLAY_POST_H
#include "pallife.h"

enum { PAL_POST_IDLE, PAL_POST_QUEUED, PAL_POST_SENT, PAL_POST_DONE, PAL_POST_FAILED };
typedef struct PAL_DisplayPost {
    unsigned long system,guest,ticket,stage,boost;
} PAL_DisplayPost;

/* Serialized Win3.1 transport. Each owner supplies a session-unique nonzero
 * ticket and retires the record before guest handle reuse or shutdown. */
int pal_display_post_prepare(PAL_DisplayPost *,unsigned long system,unsigned long guest,
                             unsigned long ticket,int boosted);
int pal_display_post_start(PAL_DisplayPost *,unsigned long system,unsigned long guest,
                           unsigned long ticket,int boosted);
void pal_display_post_event(PAL_DisplayPost *,unsigned long current,unsigned long ticket);
int pal_display_post_finish(PAL_DisplayPost *,unsigned long ticket,int delivered);

/* Resident assembly calls. Native callbacks resolve EDX as a ticket, never
 * as an address. The shell completion EBX is not the original guest. */
void PAL_LIFE_CALL pal_display_queue(unsigned long system,unsigned long ticket);
int PAL_LIFE_CALL pal_display_send(unsigned long guest,unsigned long ticket,unsigned long boost);
void PAL_LIFE_CALL pal_display_event_native(unsigned long current,unsigned long ticket);
void PAL_LIFE_CALL pal_display_done_native(unsigned long ticket,unsigned long delivered);
#endif
