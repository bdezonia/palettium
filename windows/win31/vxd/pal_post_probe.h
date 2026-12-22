/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PAL_POST_PROBE_H
#define PAL_POST_PROBE_H
#include "pal_display_post.h"
#include "palquery.h"
#include "pal_vm_timer.h"
#define PAL_POST_AX 0xe7a9u
#define PAL_POST_BX 0x5041u
#define PAL_POST_CX 0x4c44u
#define PAL_POST_DX 0x5350u
#define PAL_POST_LEGACY 0x0316u
#define PAL_POST_V317 0x0317u
#define PAL_POST_V318 0x0318u
#define PAL_POST_VERSION 0x0320u
#define PAL_BDA_VERSION 0x0324u
#define PAL_BDA_QUERY 0xd155u
enum {
    PAL_BDA_MISSING=0, PAL_BDA_PRIVATE, PAL_BDA_REENTRY, PAL_BDA_BAD_HIGH,
    PAL_BDA_PTE_FAILED, PAL_BDA_ABSENT, PAL_BDA_READ_ONLY, PAL_BDA_SHARED,
    PAL_BDA_CHANGED
};
unsigned long PAL_LIFE_CALL pal_bda_reentry(void);
unsigned long PAL_LIFE_CALL pal_bda_high(unsigned long vm);
int PAL_LIFE_CALL pal_bda_pte(unsigned long address,unsigned long *pte);
#define PAL_POST_PAIR 0xd154u
#define PAL_PAIR_SHORT 8u
#define PAL_PAIR_LONG 16u
#define PAL_POST_RACE 0xd153u
#define PAL_POST_TIMED 0xd152u
#define PAL_POST_WAIT_TIMER 5u
#define PAL_POST_START 0xd150u
#define PAL_POST_STATUS 0xd151u
#define PAL_POST_REPLY 0x4453u
#define PAL_POST_REFUSED 0xffu

typedef struct PAL_PostProbe {
    unsigned long system,sequence,closed;
    PAL_DisplayPost post;
    unsigned long timer,fired,hooked,poll_mode,poll_won;
    unsigned polls_left;
    unsigned long short_timer;
    unsigned pair,order;
    unsigned long bda_guest;
    unsigned bda_critical,bda_init;
} PAL_PostProbe;
PAL_PostProbe * PAL_LIFE_CALL pal_post_probe_state(void);
int PAL_LIFE_CALL pal_post_probe_control(PAL_PostProbe *,unsigned long,unsigned long,unsigned long);
int PAL_LIFE_CALL pal_post_probe_reply(PAL_PostProbe *,unsigned long,PAL_QueryFrame *);
#endif
