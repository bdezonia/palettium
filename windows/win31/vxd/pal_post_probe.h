/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PAL_POST_PROBE_H
#define PAL_POST_PROBE_H
#include "pal_display_post.h"
#include "palquery.h"
#define PAL_POST_AX 0xe7a9u
#define PAL_POST_BX 0x5041u
#define PAL_POST_CX 0x4c44u
#define PAL_POST_DX 0x5350u
#define PAL_POST_VERSION 0x0316u
#define PAL_POST_START 0xd150u
#define PAL_POST_STATUS 0xd151u
#define PAL_POST_REPLY 0x4453u
#define PAL_POST_REFUSED 0xffu

typedef struct PAL_PostProbe {
    unsigned long system,sequence,closed;
    PAL_DisplayPost post;
} PAL_PostProbe;
PAL_PostProbe * PAL_LIFE_CALL pal_post_probe_state(void);
int PAL_LIFE_CALL pal_post_probe_control(PAL_PostProbe *,unsigned long,unsigned long,unsigned long);
int PAL_LIFE_CALL pal_post_probe_reply(PAL_PostProbe *,unsigned long,PAL_QueryFrame *);
#endif
