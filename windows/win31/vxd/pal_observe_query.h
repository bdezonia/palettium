#ifndef PAL_OBSERVE_QUERY_H
#define PAL_OBSERVE_QUERY_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vm_observe.h"
#include "palquery.h"
#include "pal_observe_protocol.h"

typedef struct PAL_ObserveQuery {
    PAL_Observe obs;
    unsigned long epoch, install_requested;
} PAL_ObserveQuery;
int PAL_LIFE_CALL pal_observe_query_control(PAL_ObserveQuery *,
                         unsigned long msg,unsigned long h,unsigned long queried);
int PAL_LIFE_CALL pal_observe_query_reply(const PAL_ObserveQuery *,
                         unsigned long h,PAL_QueryFrame *);
#endif
