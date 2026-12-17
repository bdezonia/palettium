/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_pm_client.h"

static unsigned exchange(PAL_PmClient *c,unsigned cmd,unsigned long token,
                         unsigned long *reply,unsigned short *selector)
{
    PAL_PmWords w;
    unsigned window;
    w.ax=PAL_PM_REQUEST; w.bx=PAL_PM_TAG; w.cx=PAL_PM_VERSION;
    w.dx=(unsigned short)cmd; w.si=(unsigned short)(token&0xffffUL);
    w.di=(unsigned short)(token>>16);
    c->phase=PAL_PM_CLIENT_CALLING;
    if(!c->exchange(c->cookie,&w) || c->phase!=PAL_PM_CLIENT_CALLING ||
       w.ax!=PAL_PM_REPLY || w.bx!=PAL_PM_TAG) {
        c->phase=PAL_PM_CLIENT_FAULT;
        return 0;
    }
    window=cmd==PAL_PM_ENTER && w.dx==PAL_PM_OK;
    /* Successful ENTER alone substitutes a selector for the version.
     * Reject non-LDT, null-index and ring-0 responses. Actual privilege
     * and descriptor identity are separately qualified at the VDD. */
    if(window ? (!(w.cx&4u) || !(w.cx&0xfff8u) || !(w.cx&3u)) :
                 w.cx!=PAL_PM_VERSION) {
        c->phase=PAL_PM_CLIENT_FAULT; return 0;
    }
    if(selector) *selector=window?w.cx:0;
    *reply=(unsigned long)w.si|((unsigned long)w.di<<16);
    return w.dx;
}
int pal_pm_client_bind(PAL_PmClient *c,PAL_PmExchange call,void *cookie)
{
    unsigned long reply=0;
    if(!c || c->phase!=PAL_PM_CLIENT_EMPTY || c->exchange ||
       c->token || c->last_token || c->selector || !call) return 0;
    c->exchange=call; c->cookie=cookie;
    if(exchange(c,PAL_PM_HELLO,0,&reply,0)!=PAL_PM_OK || reply) {
        c->phase=PAL_PM_CLIENT_FAULT; return 0;
    }
    c->phase=PAL_PM_CLIENT_IDLE;
    return 1;
}
PAL_PmBeginResult pal_pm_client_begin(PAL_PmClient *c)
{
    unsigned status;
    unsigned short selector=0;
    unsigned long reply=0;
    if(!c) return PAL_PM_BEGIN_FAULT;
    if(c->phase!=PAL_PM_CLIENT_IDLE) {
        /* Nested calls cannot borrow or release the outer operation.
         * CALLING is an uncertain reentry; quarantine it. ACTIVE
         * leaves the valid outer lease untouched. */
        if(c->phase==PAL_PM_CLIENT_CALLING) c->phase=PAL_PM_CLIENT_FAULT;
        return PAL_PM_BEGIN_FAULT;
    }
    status=exchange(c,PAL_PM_ENTER,0,&reply,&selector);
    if(status==PAL_PM_BUSY && !reply) {
        c->phase=PAL_PM_CLIENT_IDLE;
        return PAL_PM_BEGIN_DEFER;
    }
    if(status!=PAL_PM_OK || !selector || !reply || reply<=c->last_token) {
        c->phase=PAL_PM_CLIENT_FAULT;
        return PAL_PM_BEGIN_FAULT;
    }
    c->token=c->last_token=reply; c->selector=selector;
    c->phase=PAL_PM_CLIENT_ACTIVE;
    return PAL_PM_BEGIN_GRANTED;
}
int pal_pm_client_active(const PAL_PmClient *c)
{
    /* Local admission only: no native mapping/authority proof. */
    return c && c->phase==PAL_PM_CLIENT_ACTIVE && c->token!=0 && c->selector!=0;
}
unsigned short pal_pm_client_window(const PAL_PmClient *c)
{
    return pal_pm_client_active(c)?c->selector:0;
}
int pal_pm_client_finish(PAL_PmClient *c,int complete)
{
    unsigned long reply=0;
    if(!c) return 0;
    if(c->phase==PAL_PM_CLIENT_CALLING) c->phase=PAL_PM_CLIENT_FAULT;
    if(!pal_pm_client_active(c)) return 0;
    c->selector=0; /* no client access once completion starts */
    if(!complete || exchange(c,PAL_PM_LEAVE,c->token,&reply,0)!=PAL_PM_OK ||
       reply!=c->token) {
        c->phase=PAL_PM_CLIENT_FAULT; /* retain uncertain token */
        return 0;
    }
    c->token=0; c->phase=PAL_PM_CLIENT_IDLE;
    return 1;
}
