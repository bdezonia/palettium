#ifndef PAL_WIN31_VDD_SESSION_H
#define PAL_WIN31_VDD_SESSION_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_entry.h"
#include "pallife.h"
#include "pal_vmm_alloc.h"
#include "vga_text_seed.h"
#include "pal_display_post.h"

struct PAL_Win31VddRuntime;
enum { PAL_VDD_FIRMWARE_FAILED=0, PAL_VDD_FIRMWARE_TEXT=1,
       PAL_VDD_FIRMWARE_UNAVAILABLE=2 };
typedef enum PAL_VddPresentation {
    PAL_VDD_PRESENTATION_UNKNOWN=0, PAL_VDD_FULLSCREEN, PAL_VDD_WINDOWED
} PAL_VddPresentation;

#include "../pal_grab_text.h"
typedef struct PAL_VddTextPair {
    PAL_VddTextFrame frame[2];
} PAL_VddTextPair;

typedef struct PAL_VddGuestRecord {
    PAL_VgaVmStorage storage;
    PAL_Win31PageBlock pages;
    PAL_Win31GuestBinding binding;
    void *extra; /* board-specific independently owned storage; never copied */
    unsigned critical,initialized,terminating;
    unsigned pif,hidden,track;
    PAL_VddPresentation presentation;
    unsigned long update_ticket,update_timer,checking_ticket;
    unsigned polls_left;
    PAL_VddTextPair *text; /* disjoint provider-owned resident workspace per guest */
    unsigned acknowledged; /* 0 = none, otherwise frame index + 1 */
    unsigned long display_ticket,acknowledged_ticket;
    PAL_DisplayPost post;
} PAL_VddGuestRecord;

/* Optional resident window-update provider. All timer, poll, public and
 * lifecycle entries must be serialized, including publication of the timer
 * handle. With ordinary_ms set, arm returns a new independently cancellable
 * handle and leaves any live timer alone. Without it the provider supersedes
 * its own ordinary polling. Arm returns a cancellable handle
 * (zero = failed, ordinary polling still intact). Deliver the captured ref and ticket on expiry.
 * Cancel consumes the timer. Check receives NULL/0 for a clean check,
 * or a frame and ticket for delivery. Copy any needed bytes before returning.
 * Complete accepted deliveries separately with the exact ref and ticket.
 * With ordinary_ms zero, maintain ordinary polling after clean, failed or completed updates,
 * including a failed capture. Serialize callbacks without re-entry. */
typedef struct PAL_VddUpdateOps {
    unsigned long (*arm)(void *,RG_VideoVmRef,unsigned long ticket,unsigned ms);
    void (*cancel)(void *,unsigned long timer);
    int (*check)(void *,RG_VideoVmRef,int boosted,const PAL_VddTextFrame *,
                 unsigned long ticket);
} PAL_VddUpdateOps;

extern const PAL_VddUpdateOps pal_vdd_vm_updates;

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
struct PAL_TextLease;
typedef struct PAL_VddSessionConfig {
    struct PAL_TextLease *text_page; /* optional private guest only */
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
    const PAL_VddUpdateOps *updates;
    /* Nonzero selects session-managed ordinary VM-time checks at this
     * interval. Zero leaves ordinary polling with the platform provider. */
    unsigned ordinary_ms;
    /* Alternative to guest_bios. Resolve each live VMCB high alias under
     * the serialized lifecycle scope. The session owns page checks and I/O. */
    unsigned long (*vm_high)(unsigned long vm);
    /* Opt in only if the platform can certify VMM has loaded this
     * generation's registered bytes and excludes switches through return
     * from VM_Critical_Init. Never infer this from a PTE alone. */
    int (*instance_owned)(void *,RG_VideoVmRef);
    /* Switched read-only validation. Requires vm_high and a serialized
     * scope. Never authorizes repair or falls back to private stores. */
    unsigned verify_instances;
} PAL_VddSessionConfig;

/* Writable, resident for the VDD lifetime. VMM owns both links once
 * accepted, even if a subsequent registration fails. */
typedef struct PAL_BiosInstance {
    unsigned next,previous,linear,bytes,type;
} PAL_BiosInstance;
enum { PAL_BIOS_ITEMS=4 };
void PAL_LIFE_CALL pal_vdd_instance_byte(unsigned long,unsigned);
unsigned PAL_LIFE_CALL pal_vdd_add_instance(PAL_BiosInstance *);

typedef struct PAL_VddSession {
    struct PAL_Win31VddRuntime *runtime;
    PAL_VddSessionConfig config;
    PAL_BiosInstance bios_items[PAL_BIOS_ITEMS];
    unsigned registration_started,registered_items;
    unsigned long startup_high,startup_mapping;
    unsigned closing,seed_unavailable;
    unsigned long last_update_ticket;
} PAL_VddSession;

/* These methods are called by the selected runtime, never by a
 * guest or independent observer. Unknown control messages returned
 * through handled=0 for the remaining real platform router. */
int pal_win31_vdd_session_bind(PAL_VddSession *,struct PAL_Win31VddRuntime *,
                               const PAL_VddSessionConfig *);
void pal_win31_vdd_session_register_bios(PAL_VddSession *);
int pal_win31_vdd_session_capture(PAL_VddSession *);
int pal_win31_vdd_session_accept(PAL_VddSession *,RG_VideoMapResult);
unsigned pal_win31_vdd_session_control(PAL_VddSession *,const PAL_VddControlFrame *,int *);
PAL_VddGuestRecord *pal_win31_vdd_session_find(PAL_VddSession *,RG_VideoVmRef);
const PAL_Win31GuestBinding *pal_win31_vdd_session_lookup(PAL_VddSession *,RG_VideoVmRef);
/* Platform input adapters pass the exact guest lifetime. Benign stale
 * expiry/irrelevant poll returns 1; 0 indicates a failed check or arm. */
int pal_win31_vdd_update_ordinary(PAL_VddSession *,PAL_VddGuestRecord *);
int pal_win31_vdd_update_hint(PAL_VddSession *,RG_VideoVmRef);
int pal_win31_vdd_update_timeout(PAL_VddSession *,RG_VideoVmRef,unsigned long ticket);
int pal_win31_vdd_update_poll(PAL_VddSession *,RG_VideoVmRef,unsigned ah);
int pal_win31_vdd_queue_frame(PAL_VddSession *,RG_VideoVmRef,unsigned long ticket,int boosted);
/* Caller owns a disjoint 4096-byte RAM page and zeroed baseline.
 * Serialize against all writers. Seed before exposure and revoke every
 * writable alias before commit. These helpers do not install mappings. */
typedef struct PAL_VddTextBaseline {
    RG_VideoVmRef ref;
    rg_u8 bytes[4096];
} PAL_VddTextBaseline;
typedef struct PAL_TextLease {
    unsigned long (PAL_LIFE_CALL *map)(unsigned long,unsigned long);
    unsigned long (PAL_LIFE_CALL *close)(unsigned long);
    unsigned long (PAL_LIFE_CALL *nul)(void);
    unsigned long (*frame)(rg_u8 *);
    PAL_VddTextBaseline base;
    RG_VideoVmRef ref;
    rg_u8 *ram;
    unsigned long handle,pfn,high;
    unsigned open,linked,busy,failed;
} PAL_TextLease;
int pal_text_reserve(PAL_VddSession *,RG_VideoVmRef);
int pal_text_map(void *,RG_VideoVmRef);
int pal_text_close(PAL_VddSession *);
int pal_text_detach(PAL_VddSession *,RG_VideoVmRef);
int pal_text_release(PAL_VddSession *,RG_VideoVmRef);
int pal_win31_vdd_text_export(PAL_VddSession *,RG_VideoVmRef,PAL_VddTextBaseline *,rg_u8 *);
int pal_win31_vdd_text_commit(PAL_VddSession *,RG_VideoVmRef,PAL_VddTextBaseline *,const rg_u8 *);
/* Serialized resident caller only. Destination is separate trusted RAM. */
int pal_win31_vdd_text_slice(PAL_VddSession *,RG_VideoVmRef,unsigned long ticket,
                            unsigned offset,unsigned count,rg_u8 *out);
int pal_win31_vdd_copy_text(PAL_VddSession *,RG_VideoVmRef,unsigned long ticket,
                            PAL_VddTextFrame *out);
int pal_win31_vdd_capture_text(PAL_VddSession *,PAL_VddGuestRecord *,PAL_VddTextFrame *);
int pal_win31_vdd_display_complete(PAL_VddSession *,RG_VideoVmRef,unsigned long ticket,
                                   int delivered);
void pal_win31_vdd_update_cancel(PAL_VddSession *,PAL_VddGuestRecord *);
void pal_win31_vdd_session_close_updates(PAL_VddSession *);
/* Rebase after a physical->private transition; never while physical. */
int pal_win31_vdd_session_refresh(PAL_VddSession *);
/* Qualified baseline VGA timing, with elapsed time in character clocks. */
int pal_win31_vdd_guest_refresh(void *,PAL_VgaVmStorage *);
#endif
