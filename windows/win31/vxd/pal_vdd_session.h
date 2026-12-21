#ifndef PAL_WIN31_VDD_SESSION_H
#define PAL_WIN31_VDD_SESSION_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_entry.h"
#include "pal_vmm_alloc.h"
#include "vga_text_seed.h"

struct PAL_Win31VddRuntime;
enum { PAL_VDD_FIRMWARE_FAILED=0, PAL_VDD_FIRMWARE_TEXT=1,
       PAL_VDD_FIRMWARE_UNAVAILABLE=2 };
typedef enum PAL_VddPresentation {
    PAL_VDD_PRESENTATION_UNKNOWN=0, PAL_VDD_FULLSCREEN, PAL_VDD_WINDOWED
} PAL_VddPresentation;

typedef struct PAL_VddGuestRecord {
    PAL_VgaVmStorage storage;
    PAL_Win31PageBlock pages;
    PAL_Win31GuestBinding binding;
    void *extra; /* board-specific independently owned storage; never copied */
    unsigned critical,initialized,terminating;
    unsigned pif,hidden,track;
    PAL_VddPresentation presentation;
} PAL_VddGuestRecord;

/* Platform callbacks perform actual BIOS/board/OS work, not generic
 * ownership. All are resident and synchronous. Scope certifies real
 * VMM notification, nonrunning new/stopped VM, serialization, and
 * exact roster (including a new VM during Create_VM). At Destroy_VM
 * it certifies that the stopped VM cannot execute again and its
 * native lifetime is about to end. No cached VM handles as authority.
 * BIOS callback at initial capture reads the quiet firmware BDA.
 * Explicit UNAVAILABLE (e.g. startup in graphics mode) permits
 * system-only boot but refuses new DOS guests. FAILED or a bad
 * qualified text capture is terminal. Guest
 * callback installs and reads back BDA compatible with the seed.
 * guest_prepare binds/rebases a real private model after publication;
 * refresh rechecks/rebases it when its saved snapshot changes.
 */
typedef struct PAL_VddSessionConfig {
    PAL_VddGuestRecord *records;
    unsigned count;
    PAL_VgaTextSeed *seed;
    void *seed_extra;
    PAL_VgaSeedExtra seed_copy;
    void *cookie;
    int (*scope)(void *,const PAL_VddControlFrame *);
    int (*startup_bios)(void *,RG_VideoVmRef,PAL_VgaTextBios *);
    int (*guest_bios)(void *,RG_VideoVmRef,const PAL_VgaTextBios *,PAL_VgaTextBios *);
    int (*guest_prepare)(void *,PAL_VgaVmStorage *);
    int (*refresh)(void *,PAL_VgaVmStorage *);
} PAL_VddSessionConfig;

typedef struct PAL_VddSession {
    struct PAL_Win31VddRuntime *runtime;
    PAL_VddSessionConfig config;
    unsigned closing,seed_unavailable;
} PAL_VddSession;

/* These methods are called by the selected runtime, never by a
 * guest or independent observer. Unknown control messages returned
 * through handled=0 for the remaining real platform router. */
int pal_win31_vdd_session_bind(PAL_VddSession *,struct PAL_Win31VddRuntime *,
                               const PAL_VddSessionConfig *);
int pal_win31_vdd_session_capture(PAL_VddSession *);
int pal_win31_vdd_session_accept(PAL_VddSession *,RG_VideoMapResult);
unsigned pal_win31_vdd_session_control(PAL_VddSession *,const PAL_VddControlFrame *,int *);
PAL_VddGuestRecord *pal_win31_vdd_session_find(PAL_VddSession *,RG_VideoVmRef);
const PAL_Win31GuestBinding *pal_win31_vdd_session_lookup(PAL_VddSession *,RG_VideoVmRef);
/* Rebase after a physical->private transition; never while physical. */
int pal_win31_vdd_session_refresh(PAL_VddSession *);
#endif
