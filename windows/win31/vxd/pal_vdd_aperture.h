#ifndef PAL_WIN31_VDD_APERTURE_H
#define PAL_WIN31_VDD_APERTURE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_fence.h"

/* No exported guest API or arbitrary descriptor entry. Native callers
 * must supply verified system/current handles in resident scope. */
typedef struct PAL_VddDescriptor {
    unsigned long low,high;
} PAL_VddDescriptor;
unsigned long PAL_LIFE_CALL pal_vdd_os_high_linear(unsigned long vm);
void PAL_LIFE_CALL pal_vdd_os_build_aperture(unsigned long base,PAL_VddDescriptor *);
unsigned long PAL_LIFE_CALL pal_vdd_os_alloc_aperture(unsigned long vm,const PAL_VddDescriptor *);
void PAL_LIFE_CALL pal_vdd_os_get_aperture(unsigned long vm,unsigned long sel,PAL_VddDescriptor *);
int PAL_LIFE_CALL pal_vdd_os_set_aperture(unsigned long vm,unsigned long sel,const PAL_VddDescriptor *);

/* Fixed _PhysIntoV86(A0h,vm,A0h,16,0). Native caller only;
 * never called with a guest VM, arbitrary range or guest arguments. */
int PAL_LIFE_CALL pal_vdd_os_map_a000(unsigned long vm);

typedef enum PAL_VddApertureState {
    PAL_VAP_EMPTY=0,PAL_VAP_CLOSED,PAL_VAP_FENCED,PAL_VAP_OPEN,PAL_VAP_FAULT
} PAL_VddApertureState;
typedef enum PAL_VddApertureResult {
    PAL_VAP_INPUT=0,PAL_VAP_DEFER,PAL_VAP_SCOPE,PAL_VAP_IDENTITY,
    PAL_VAP_MAPPING,PAL_VAP_DESCRIPTOR,PAL_VAP_ALLOC,
    PAL_VAP_V86,PAL_VAP_OK,PAL_VAP_AUTHORITY,PAL_VAP_GRANT,PAL_VAP_CONTAINED
} PAL_VddApertureResult;
typedef struct PAL_Win31VddAperture {
    PAL_Win31VddFence fence; /* immutable association once allocated */
    const RG_VideoMap *map;
    RG_VideoVmRef system;
    unsigned long base,selector;
    PAL_VddDescriptor closed;
    PAL_VddApertureState state;
    /* Our map operation may have had effects even on service failure.
     * Zero is NOT proof that all aliases are denied; readback required. */
    unsigned raw_may_be_mapped,contain_attempted;
} PAL_Win31VddAperture;

/* One zero-initialized resident instance for a session, never copied or
 * reset after an allocation attempt. Start only after system PM is ready,
 * under external full scope, with system current and drained producer.
 * Allocate a non-present 16-bit data descriptor on the existing system
 * V86 high alias (A0000..AFFFF). No mapping is created. Keep selector
 * private; no freeing/recycling during the session. */
PAL_VddApertureResult pal_win31_vdd_aperture_alloc(PAL_Win31VddAperture *,
                                  const PAL_Win31VddFence *,const RG_VideoMap *);
/* Mandatory additional pure resident authority/route proof: platform
 * owns the actual VGA hardware, has qualified the active A000 mode,
 * and can exclude system V86/nested access,
 * unrelated PM aliases and incompatible raw ports throughout the grant,
 * including after cooperative producer admission until revocation;
 * new VM creation must not inherit a live system mapping.
 * Neither logical map ownership nor serialized callback scope alone
 * supplies that guarantee. No affirmative native implementation. */
typedef int (*PAL_VddApertureGrantProof)(void *,const RG_VideoMap *,RG_VideoVmRef);
/* FENCED -> OPEN: fresh complete closed audit, fixed physical page map,
 * fresh exact system-only A000 audit, descriptor activation, repeat
 * audit. The report is the last attempted read-only audit (result INPUT
 * if not attempted). No token issuance, port grant or automatic resume.
 * Failed/partial grant freezes instance; caller must keep all producers
 * stopped. An explicit one-shot containment is available below. */
PAL_VddApertureResult pal_win31_vdd_aperture_open(PAL_Win31VddAperture *,
                    PAL_VddApertureGrantProof,void *,PAL_VddFenceReport *);
/* Close descriptor first, then the existing all-VM V86 fence. Fresh
 * readback verifies this descriptor and its exact PTEs. Cached segment
 * state alone is not trusted. Not a complete all-PM-alias/port fence.
 * Fault/partial effects require platform quarantine; no automatic retry. */
PAL_VddApertureResult pal_win31_vdd_aperture_fence(PAL_Win31VddAperture *,
                                                     PAL_VddFenceReport *);
/* Terminal containment after our uncertain raw grant or revoke. Under
 * re-established full scope and actual system identity, close a known
 * descriptor if possible and run the full V86 fence even if descriptor
 * readback fails. Success proves only this descriptor and V86 closure,
 * never permits recovery/reopen. State remains FAULT. A failed attempt
 * is terminal; no blind retries or resume. */
PAL_VddApertureResult pal_win31_vdd_aperture_contain(PAL_Win31VddAperture *,
                                                     PAL_VddFenceReport *);
#endif
