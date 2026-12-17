/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_pm_client.h"

static unsigned exchange(PAL_PmClient *c,unsigned cmd,unsigned long token,
                         unsigned long *reply)
{
    PAL_PmWords w;
    w.ax=PAL_PM_REQUEST; w.bx=PAL_PM_TAG; w.cx=PAL_PM_VERSION;
    w.dx=(unsigned short)cmd; w.si=(unsigned short)(token&0xffffUL);
    w.di=(unsigned short)(token>>16);
    c->phase=PAL_PM_CLIENT_CALLING;
    if(!c->exchange(c->cookie,&w) || c->phase!=PAL_PM_CLIENT_CALLING ||
       w.ax!=PAL_PM_REPLY || w.bx!=PAL_PM_TAG || w.cx!=PAL_PM_VERSION) {
        c->phase=PAL_PM_CLIENT_FAULT;
        return 0;
    }
    *reply=(unsigned long)w.si|((unsigned long)w.di<<16);
    return w.dx;
}
int pal_pm_client_bind(PAL_PmClient *c,PAL_PmExchange call,void *cookie)
{
    unsigned long reply=0;
    if(!c || c->phase!=PAL_PM_CLIENT_EMPTY || c->exchange ||
       c->token || c->last_token || !call) return 0;
    c->exchange=call; c->cookie=cookie;
    if(exchange(c,PAL_PM_HELLO,0,&reply)!=PAL_PM_OK || reply) {
        c->phase=PAL_PM_CLIENT_FAULT; return 0;
    }
    c->phase=PAL_PM_CLIENT_IDLE;
    return 1;
}
PAL_PmBeginResult pal_pm_client_begin(PAL_PmClient *c)
{
    unsigned status;
    unsigned long reply=0;
    if(!c) return PAL_PM_BEGIN_FAULT;
    if(c->phase!=PAL_PM_CLIENT_IDLE) {
        /* Nested calls cannot borrow or release the outer operation.
         * CALLING is an uncertain reentry; quarantine it. ACTIVE
         * leaves the valid outer lease untouched. */
        if(c->phase==PAL_PM_CLIENT_CALLING) c->phase=PAL_PM_CLIENT_FAULT;
        return PAL_PM_BEGIN_FAULT;
    }
    status=exchange(c,PAL_PM_ENTER,0,&reply);
    if(status==PAL_PM_BUSY && !reply) {
        c->phase=PAL_PM_CLIENT_IDLE;
        return PAL_PM_BEGIN_DEFER;
    }
    if(status!=PAL_PM_OK || !reply || reply<=c->last_token) {
        c->phase=PAL_PM_CLIENT_FAULT;
        return PAL_PM_BEGIN_FAULT;
    }
    c->token=c->last_token=reply;
    c->phase=PAL_PM_CLIENT_ACTIVE;
    return PAL_PM_BEGIN_GRANTED;
}
int pal_pm_client_active(const PAL_PmClient *c)
{
    /* Local admission only: no native mapping/authority proof. */
    return c && c->phase==PAL_PM_CLIENT_ACTIVE && c->token!=0;
}
int pal_pm_client_finish(PAL_PmClient *c,int complete)
{
    unsigned long reply=0;
    if(!c) return 0;
    if(c->phase==PAL_PM_CLIENT_CALLING) c->phase=PAL_PM_CLIENT_FAULT;
    if(!pal_pm_client_active(c)) return 0;
    if(!complete || exchange(c,PAL_PM_LEAVE,c->token,&reply)!=PAL_PM_OK ||
       reply!=c->token) {
        c->phase=PAL_PM_CLIENT_FAULT; /* retain uncertain token */
        return 0;
    }
    c->token=0; c->phase=PAL_PM_CLIENT_IDLE;
    return 1;
}
