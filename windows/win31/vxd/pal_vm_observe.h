#ifndef PAL_VM_OBSERVE_H
#define PAL_VM_OBSERVE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_vm.h"

/* Diagnostic-only Win3.1 adapter, not an installed VDD.
 * We register real opaque handles with the shared generation registry,
 * but have NO qualified video images, mapping fences or hardware grants.
 * Native initialization is evidence of VM lifetime, not image readiness.
 * Everything is caller-owned, zero-initialized and serialized.
 * This fixed capacity belongs only to the diagnostic, not common code.
 * Do not copy a live observer. */
#define PAL_OBSERVE_SLOTS 5
enum {
    PAL_VM_SYS_CRITICAL_INIT=0, PAL_VM_DEVICE_INIT=1,
    PAL_VM_INIT_COMPLETE=2, PAL_VM_SYS_VM_INIT=3,
    PAL_VM_SYS_VM_TERMINATE=4, PAL_VM_SYSTEM_EXIT=5,
    PAL_VM_SYS_CRITICAL_EXIT=6, PAL_VM_CREATE=7,
    PAL_VM_CRITICAL_INIT=8, PAL_VM_INIT=9, PAL_VM_TERMINATE=10,
    PAL_VM_NOT_EXECUTABLE=11, PAL_VM_DESTROY=12, PAL_VM_SUSPEND=13,
    PAL_VM_RESUME=14, PAL_VM_SET_DEVICE_FOCUS=15
};
typedef enum PAL_ObserveStage {
    PAL_OBS_EMPTY=0, PAL_OBS_ATTACHED, PAL_OBS_CRITICAL,
    PAL_OBS_INITIALIZED, PAL_OBS_TERMINATING, PAL_OBS_STOPPED
} PAL_ObserveStage;
typedef struct PAL_ObserveSlot {
    RG_VideoVm vm;
    RG_VideoContext context;
    unsigned char identity; /* unique identity only; NOT a saved image */
    PAL_ObserveStage stage;
    unsigned suspended;
} PAL_ObserveSlot;
typedef struct PAL_Observe {
    RG_VideoOwner owner;
    RG_VideoVmRegistry registry;
    PAL_ObserveSlot slots[PAL_OBSERVE_SLOTS];
    unsigned long seen, created, initialized, destroyed;
    unsigned long suspends, resumes, terminations, stopped;
    unsigned long missed, refused, unexpected_hardware;
    unsigned init_complete, closing, exited;
} PAL_Observe;

/* Observe one actual control notification. Only Device_Init uses queried
 * (Get_Sys_VM_Handle). No flags/CF translation: observer failures MUST
 * NOT fail a guest or claim to authorize execution. Nonzero = recorded
 * or intentionally ignored; zero = diagnostic loss/refusal (counted).
 * A capacity miss does not create an entry or evict another VM.
 * Code is host-qualified only until separately linked and native-tested. */
int pal_vm_observe_control(PAL_Observe *,unsigned long message,
                           unsigned long handle,unsigned long queried);
const PAL_ObserveSlot *pal_vm_observe_find(const PAL_Observe *,unsigned long);
#endif
