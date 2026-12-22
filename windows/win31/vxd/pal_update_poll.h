/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PAL_UPDATE_POLL_H
#define PAL_UPDATE_POLL_H
#define PAL_UPDATE_POLLS 4u
/* Caller owns a live pending request in this exact VM. */
static int pal_update_poll_due(unsigned *left,unsigned ah)
{
    if((ah!=1 && ah!=0x11) || !*left) return 0;
    return --*left==0;
}
#endif
