#ifndef PAL_WIN31_VDD_RESOURCE_NATIVE_H
#define PAL_WIN31_VDD_RESOURCE_NATIVE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_resources.h"
#include "pallife.h"

/* Exact Win386 flat C ABI, no direct hardware I/O. These shims are
 * NOT a public VxD API. They are only for the selected VDD's resident
 * initialization code, never guest-supplied pointers or ports.
 * Hook wrappers link to fixed external resident callback symbols;
 * there is intentionally no stub implementation of either callback.
 */
unsigned long PAL_LIFE_CALL pal_vdd_os_version(void); /* low AX */
unsigned long PAL_LIFE_CALL pal_vdd_os_system(void); /* EBX */
int PAL_LIFE_CALL pal_vdd_os_query(unsigned long,unsigned long *);
int PAL_LIFE_CALL pal_vdd_os_assign(void); /* fixed A0h,32,0,0 */
int PAL_LIFE_CALL pal_vdd_os_hook_page(unsigned);
int PAL_LIFE_CALL pal_vdd_os_install_port(unsigned);
void PAL_LIFE_CALL pal_vdd_os_enable_global(unsigned);

/* Actual DDB/ABI, single-adapter and decode-coverage proof remains
 * the future selected replacement's responsibility. No default
 * affirmative attestation and no installed driver in this revision.
 * Must be pure, synchronous, resident and stable across init phases. */
typedef int (*PAL_VddNativeAttest)(void *,unsigned long,
                                  const PAL_VgaResourcePorts *);
typedef enum PAL_VddNativeError {
    PAL_VDD_NATIVE_NONE=0, PAL_VDD_NATIVE_INPUT, PAL_VDD_NATIVE_VERSION,
    PAL_VDD_NATIVE_SYSTEM, PAL_VDD_NATIVE_POLICY, PAL_VDD_NATIVE_SEQUENCE
} PAL_VddNativeError;
typedef struct PAL_Win31VddNative {
    PAL_Win31VddResources resources;
    PAL_VddNativeAttest attest;
    void *attest_cookie;
    unsigned long version,system;
    unsigned in_control; /* 0 outside, 1 Sys_Critical_Init, 2 Device_Init */
    PAL_VddNativeError error;
    unsigned closed;
} PAL_Win31VddNative;

/* Call from the actual DDB control entry only. Global reservation
 * at Sys_Critical_Init uses no VM handle (early EBX ignored).
 * At Device_Init verify Get_VMM_Version reports 030Ah ABI and
 * Get_Sys_VM_Handle matches the notification, plus inherited claim.
 * No call to the registration policy from a probe or user API.
 * A failure MUST abort Windows startup. Never retry in this object. */
int pal_win31_vdd_native_reserve(PAL_Win31VddNative *,unsigned long control,
        unsigned long handle,const PAL_VgaResourcePorts *,PAL_VddNativeAttest,void *);
int pal_win31_vdd_native_register(PAL_Win31VddNative *,unsigned long control,
                                  unsigned long handle);
int pal_win31_vdd_native_registered(const PAL_Win31VddNative *);
void pal_win31_vdd_native_close(PAL_Win31VddNative *);
#endif
