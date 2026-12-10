#ifndef PAL_LIFE_H
#define PAL_LIFE_H
/* SPDX-License-Identifier: Apache-2.0 */
/* Tiny diagnostic state, not the real video VM registry. The caller
 * serializes control notifications and supplies the system handle
 * query only during Device_Init. Four DWORDs in the native assembly. */
typedef struct PAL_Life {
    unsigned long system, guest, stage, guest_stage;
} PAL_Life;
enum { PAL_LIFE_OK=0, PAL_LIFE_FAIL_INIT=1, PAL_LIFE_REPORT=2 };
#ifdef __WATCOMC__
#define PAL_LIFE_CALL __cdecl
#else
#define PAL_LIFE_CALL
#endif
int PAL_LIFE_CALL pal_life_step(PAL_Life *,unsigned long message,
                               unsigned long handle,unsigned long queried);
#endif
