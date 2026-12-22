/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PAL_VM_TIMER_H
#define PAL_VM_TIMER_H
#include "pallife.h"
int PAL_LIFE_CALL pal_poll_install(void);
void PAL_LIFE_CALL pal_poll_observe(unsigned long vm,unsigned ah);
unsigned long PAL_LIFE_CALL pal_poll_lock(void);
void PAL_LIFE_CALL pal_poll_unlock(unsigned long flags);
unsigned long PAL_LIFE_CALL pal_timer_arm(unsigned long vm,unsigned long ticket,unsigned ms);
void PAL_LIFE_CALL pal_timer_cancel(unsigned long timer);
void PAL_LIFE_CALL pal_timer_expired(unsigned long ticket,unsigned long vm);
#endif
