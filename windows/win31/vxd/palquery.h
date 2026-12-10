#ifndef PAL_QUERY_H
#define PAL_QUERY_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pallife.h"

/* Native layout: seven DWORDs; client frame prefix is eight DWORDs.
 * On 64-bit hosts fields are widened, but low DWORD semantics tested. */
typedef struct PAL_Query {
    PAL_Life life;
    unsigned long seen, passed, install_requested;
} PAL_Query;

typedef struct PAL_QueryFrame {
    unsigned long edi, esi, ebp, reserved, ebx, edx, ecx, eax;
} PAL_QueryFrame;

enum {
    PAL_Q_OK=0, PAL_Q_FAIL=1, PAL_Q_INSTALL=2
};
#define PAL_Q_AX 0xe7a9u
#define PAL_Q_BX 0x5041u
#define PAL_Q_CX 0x4c56u
#define PAL_Q_DX 0x4d4du
#define PAL_Q_SI 0x0229u
#define PAL_Q_DI 0xa55au
#define PAL_Q_REPLY 0x504cu

int PAL_LIFE_CALL pal_query_control(PAL_Query *,unsigned long message,
                                   unsigned long handle,unsigned long queried);
int PAL_LIFE_CALL pal_query_reply(const PAL_Query *,unsigned long handle,
                                 PAL_QueryFrame *);
#endif
