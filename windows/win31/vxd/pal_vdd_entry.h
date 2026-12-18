#ifndef PAL_WIN31_VDD_ENTRY_H
#define PAL_WIN31_VDD_ENTRY_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_resource_native.h"
#include "pal_vmm_io.h"
#include "pal_vmm_page.h"

/* Native control entry's saved register envelope, not a client frame.
 * ESP is the PUSHAD-saved value and never a writable guest stack.
 * Only valid during a synchronous control callback. No mutation.
 * Future resident router must implement every relevant 3.1 notification.
 * Only a notification documented to accept a veto may return VETO.
 * FATAL stops Windows, rather than reporting success to the VMM.
 */
typedef struct PAL_VddControlFrame {
    unsigned long edi,esi,ebp,saved_esp,ebx,edx,ecx,eax,eflags;
} PAL_VddControlFrame;
enum { PAL_VDD_CONTROL_OK=0, PAL_VDD_CONTROL_VETO=1,
       PAL_VDD_CONTROL_FATAL=2 };
/* The actual platform router performs additional global initialization,
 * startup consistency checks, system bootstrap, VM lifecycle, message
 * mode and shutdown. It must never claim success for unimplemented work.
 * Runtime composes system startup; actual platform must provide remaining policy.
 */
typedef unsigned (*PAL_VddControlRoute)(void *,const PAL_VddControlFrame *);
typedef enum PAL_VddStartupStage {
    PAL_VDD_START_EMPTY=0, PAL_VDD_START_RESERVED, PAL_VDD_START_HOOKED,
    PAL_VDD_START_CHECKED, PAL_VDD_START_SYSTEM_INIT, PAL_VDD_START_SYSTEM,
    PAL_VDD_START_FAILED,
    PAL_VDD_START_EXIT
} PAL_VddStartupStage;
typedef struct PAL_Win31VddControlContext {
    PAL_Win31VddNative *native;
    const PAL_VgaResourcePorts *ports;
    PAL_VddNativeAttest attest;
    void *attest_cookie;
    PAL_VddControlRoute route;
    void *route_cookie;
    PAL_VddStartupStage stage;
    unsigned busy;
} PAL_Win31VddControlContext;
/* First three controls gate v0248 registration and platform init; Sys_VM_Init
 * requires that startup completed, but only platform route may bootstrap.
 * Actual router receives all later notifications unmodified. Startup errors
 * are terminal; early veto is permitted, later incomplete system is fatal.
 * A platform veto is meaningful only for documented vetoable notifications.
 */
unsigned pal_win31_vdd_control_step(PAL_Win31VddControlContext *,
                                           const PAL_VddControlFrame *);
extern PAL_Win31VddControlContext pal_vdd_control_context;
unsigned PAL_LIFE_CALL pal_vdd_control_dispatch_native(const PAL_VddControlFrame *);

/* Only a completed, independently verified fault resolution can return 1.
 * The router distinguishes direct owner mapping and checked private/
 * mediated retirement when the actual V86 scope is supplied.
 * Hook_V86_Page gives a page number (not CR2 or a client frame).
 * No guessed address, no blank page substitution, no success stub.
 */
int PAL_LIFE_CALL pal_vdd_page_resolve_native(unsigned long page,unsigned long vm);

/* Private scalar I/O completion. The OS adapter, not a user process,
 * supplies this immutable association; no default affirmative proof.
 * verify_current is a pure, synchronous resident proof that this is the
 * actual active callback in the serialized registry/owner/map domain,
 * with all other producers fenced. It must remain valid until return;
 * it is not an entry-point lock or scheduling operation. No native proof
 * supplied in this revision.
 */
typedef int (*PAL_VddCurrentProof)(void *,unsigned long);
struct PAL_Win31VddContext;
typedef struct PAL_Win31VddIoContext {
    const PAL_Win31VddNative *native;
    const RG_VideoMap *map;
    PAL_Win31GuestLookup lookup;
    void *lookup_cookie;
    PAL_VddCurrentProof verify_current;
    void *proof_cookie;
    struct PAL_Win31VddContext *physical; /* exact resident owner backend */
} PAL_Win31VddIoContext;

/* Scalar native accumulator address points into the bridge's PUSHAD
 * frame, not into guest memory. Return exactly 1 only after a fully
 * handled owner or private event; zero leaves accumulator unchanged and MUST
 * NOT return normally to VMM. No untracked physical fallback, no split/Simulate_IO,
 * no implicit instruction retirement. Caller owns serialization.
 */
int pal_win31_vdd_io_complete(const PAL_Win31VddIoContext *,
                         unsigned long *acc,unsigned long vm,
                         unsigned long type,unsigned long port);

/* Supplied ONLY by the actual selected replacement VDD. Intentionally
 * configured once by selected runtime; no fabricated production context.
 */
extern PAL_Win31VddIoContext pal_vdd_io_context;
int PAL_LIFE_CALL pal_vdd_io_dispatch_native(unsigned long *acc,
                         unsigned long vm,unsigned long type,unsigned long port);
#endif
