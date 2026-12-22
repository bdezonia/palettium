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
#define PAL_BDA_V324 0x0324u
#define PAL_BDA_V326 0x0326u
#define PAL_BDA_VERSION 0x0328u
enum {
    PAL_REF_NONE, PAL_REF_OK, PAL_REF_CONTEXT, PAL_REF_ALIAS, PAL_REF_SETUP_FAILED
};
/* Diagnostic comparisons only. A nonpresent entry is never a usable PFN. */
#define PAL_ACCESS_CLEAR 1u
#define PAL_START_BITS 2u
#define PAL_GUEST_BITS 4u
#define PAL_DESCRIPTOR_TAG 8u
/* One 16-bit result per stage. Three page states, current VM identity
 * and frame equality flags. No physical or linear addresses in the reply. */
enum {
    PAL_PAGE_NONE, PAL_PAGE_RW, PAL_PAGE_RO, PAL_PAGE_ZERO,
    PAL_PAGE_ABSENT, PAL_PAGE_FAILED, PAL_PAGE_INVALID, PAL_PAGE_CHANGED
};
#define PAL_GUEST_SHIFT 3u
#define PAL_LOW_SHIFT 6u
#define PAL_CURRENT_SYSTEM 0x0200u
#define PAL_CURRENT_GUEST 0x0400u
#define PAL_SAME_HIGH 0x0800u
#define PAL_LOW_SYSTEM 0x1000u
#define PAL_LOW_GUEST 0x2000u
#define PAL_CONTEXT_CHANGED 0x4000u
#define PAL_REENTERED 0x8000u
unsigned long PAL_LIFE_CALL pal_bda_current(void);
#define PAL_CURSOR_VERSION 0x0334u
#define PAL_PASSIVE_ARM 0xd15au
#define PAL_GUEST_MAPS 0xd15bu
#define PAL_OWNER_MAPS 0xd15cu
#define PAL_BLOCKS 7u
#define PAL_BYTES 43u
/* First seven bytes are 484h..48Ah, then 449h..466h, 4A8h..4ABh,
 * 410h..411h. Transfer seven bytes per call, pad last block with zero. */
#define PAL_OFFSET(i) ((i)<7u?0x484u+(i):(i)<37u?0x449u+(i)-7u: \
                       (i)<41u?0x4a8u+(i)-37u:0x410u+(i)-41u)
#define PAL_HIGH_CRITICAL 0xd158u
#define PAL_HIGH_INIT 0xd159u
#define PAL_CURSOR_ARM 0xd156u
#define PAL_CURSOR_END 0xd157u
#define PAL_CURSOR_MARK 0x0713u
#ifndef __WATCOMC__
unsigned pal_test_high(unsigned long);
unsigned pal_test_cursor(unsigned long);
#endif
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

#define PAL_TRACE_VERSION 0x0337u
#define PAL_TRACE_BEGIN 0xd700u
#define PAL_TRACE_ROW 0xd701u
#define PAL_TRACE_ROWS 64u
#define PAL_TRACE_VMS 8u
#define PAL_TRACE_REUSE 0x0100u
#define PAL_TRACE_ORPHAN 0x0200u
#define PAL_TRACE_OVERLAP 0x0400u
#define PAL_TRACE_SYSTEM 0x0800u
#define PAL_TRACE_TARGET 0x1000u
#define PAL_TRACE_OTHER 0x1800u
#define PAL_TRACE_NESTED 0x2000u
#define PAL_TRACE_CHANGED 0x4000u
#define PAL_TRACE_CLOSED 0x8000u
#define PAL_TRACE_UNKNOWN 0x2000u
#define PAL_TRACE_MEMBER 0x4000u
#define PAL_TRACE_CURRENT 0x8000u
unsigned long PAL_LIFE_CALL pal_life_next(unsigned long);

typedef struct PAL_PostProbe {
    unsigned long system,sequence,closed;
    PAL_DisplayPost post;
    unsigned long timer,fired,hooked,poll_mode,poll_won;
    unsigned polls_left;
    unsigned long short_timer;
    unsigned pair,order;
    unsigned long bda_guest;
    unsigned bda_critical,bda_init;
    unsigned long system_base,system_pte;
    unsigned reference,critical_ref,init_ref;
    unsigned long marker_owner,marker_guest;
    unsigned marker_invalid,marker_critical,marker_init;
    unsigned char critical_high[52],init_high[52];
    unsigned owner_critical,owner_init;
    unsigned long life_handle[PAL_TRACE_VMS];
    unsigned life_started,life_busy,life_drop,life_total,life_live,life_count;
    unsigned short life_rows[PAL_TRACE_ROWS][2];
} PAL_PostProbe;
PAL_PostProbe * PAL_LIFE_CALL pal_post_probe_state(void);
int PAL_LIFE_CALL pal_post_probe_control(PAL_PostProbe *,unsigned long,unsigned long,unsigned long);
int PAL_LIFE_CALL pal_post_probe_reply(PAL_PostProbe *,unsigned long,PAL_QueryFrame *);
#endif
