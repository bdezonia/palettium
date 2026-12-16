#ifndef PAL_VMM_NATIVE_H
#define PAL_VMM_NATIVE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vmm_alloc.h"
#include "pallife.h"
/* Native wrappers implement documented Win3.1 VMM stack ABI. The same
 * symbols are defined by host mocks for fault-injection tests. */
unsigned long PAL_LIFE_CALL pal_mem_native_allocate(void *,unsigned long,rg_u8 **);
unsigned long PAL_LIFE_CALL pal_mem_native_info(void *,unsigned long,rg_u8 **);
int PAL_LIFE_CALL pal_mem_native_free(void *,unsigned long);
#endif
