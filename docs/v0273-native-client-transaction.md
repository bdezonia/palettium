# v0273 — reuse the qualified native client boundary

## Native v0272 result: actual retirement qualified

After correcting the copied diagnostic version, the user ran the
matching v0272 PALRET in Windows 3.1 Enhanced mode. Original report:
`handoff/evidence/v0272-native-PALRET.TXT`.

    Enhanced detection AX=0A03
    Before AX=5254 BX=0272 state=1 reason=0 retired=0 first_flags_hi=0000 last_flags_hi_low=00 faults=0
    Reservation detail=1 (eligible) observed=1FFF system_D0_PTE=000D0007
    Device_Init global_C0_DF=00010000 system_C0_DF=00010000
    Critical_Init pre_C0_DF=00000000 post_C0_DF=00010000
    Allocation detail=1 (eligible) pages_low=0001 PTE=004AA267
    Allocation linear=8075C000 info_linear=8075C000
    Client DX:AX=12365A7B expected=12365A7B
    After AX=5254 BX=0272 state=3 reason=0 retired=2 first_flags_hi=0002 last_flags_hi_low=02 faults=2
    Fault flags first=00023246 last=00023206
    Client detail=1 (eligible) ARM stage=9 callback=80666F70
    Client VMCB_frame=80666F70 high=83C00000
    Client PTE first=004A9067 last=004A9067
    ARM code=0001C345 PFN=004B2000
    Result: PASS: NATIVE V86 BYTE MOV RETIREMENT

Concrete evidence: global claim before and after early allocation,
actual private fixed RAM mapping with both V86 aliases closed,
matching native INT2F EBP and VMCB frame, two known instructions
faulted and retired exactly once, full destination/sentinel proof
and unchanged fallback byte verified by the successful Finish.
Native U/S was set in the PG_SYS and frame PTEs, confirming that
v0271's supervisor-only predicate was inappropriate. RF was NOT
set in either native observed fault flags; the RF-clear path remains
host-tested only. This qualifies the Win3.1 client pointer/offset
and read/advance/writeback behavior for the exact tested byte MOV
sequence. It does not qualify every opcode, all possible VM/debug
states, production physical owner mediation, or arbitrary memory
protection. No second native D0 test needed for this checkpoint.

The earlier v0272 EXE report with unreplied multiplex request was
not a native rejection of this matching test; the successful
versioned report supersedes it. Do not confuse those results.

## Shared native client and once-only memory completion

New `pal_v86_client.h/c` extracts the native Win3.1 client-frame
layout and checking from the diagnostic. Its service boundary
(current VM, VMCB locator, PTE copy, byte read, DWORD write) is
explicit, synchronous and independent of chipset, reservation,
aperture backing, or physical bus. PALRET uses the same native
services and remains a consumer; D0 reservation and exact test
sentinels remain inside PALRET. No implicit approval for a
native producer, no unqualified EBP from Hook_V86_Page, no CR2.

The reusable binding must be fresh/zero for a new lifetime or
stable within one isolated checked lifetime. Current VM and
VMCB pointer/high alias are verified with writable mapped frame
endpoints; optionally match a real INT2F callback frame. User/
supervisor PTE bit is not a frame ownership check. Low/high V86
alias validation uses matching physical frames and access bits;
read-only PTE outputs are poisoned. For native completion, prove
the exact reported hooked A0..FF page closed at both aliases.

The bounded transaction consumes a previously decoded scalar
byte MOV and original native snapshot. The caller must already
guarantee serialized current callback/exact lifetime, stable
code, and no debug/watchpoint or interrupt-shadow semantics
needing reproduction. It validates the closed page, instruction
metadata and exact unchanged client before calling the byte event
once, then rechecks frame and closure after that event. Only
after success can the destination register byte (for read), the
permitted RF clear (if authorized), and IP-last be published.
Reread and compare the entire normalized client frame and closed
aliases. Results distinguish:
- REFUSED: no event called;
- EVENT_FAILED: attempted event, no native frame publication;
- STATE_LOST: successful byte event but late native frame/closure
  failed, no publication;
- PUBLISH_FAILED: one or more native frame stores attempted;
- RETIRED: all checks, event and publication verified.

The three post-event failure classes are terminal; no retry or
physical mapping. Caller is responsible for terminal disposition.
RF clear requires explicit separate ordinary-MOV fault authority;
the shared general decoder retains strict TF/RF refusal. The
native v0272 run did not observe RF, so do not infer a general
restart/debug policy. No widening of opcode grammar.

## Real private VGA-family image connection

`pal_win31_page_native_instruction` is a new staged private
page entry using the shared native transaction and an actual
`pal_win31_page_byte` image event, separate from the normalized
`pal_win31_page_instruction`. Resolve the exact registry ref and
private binding, require a real serialized scope callback with
no affirmative default. It is the caller's contract to exclude
all competing producers and debug/shadow semantics throughout;
a current-VM query is necessary but not sufficient proof.

Decode actual bytes only in conventional guest RAM (10000..9FFFF),
check low/high alias access and PFN for each byte, exclude frame
zero and physical video/ROM range A0000..FFFFF, and recheck the
exact byte/PFN witness before and after the model operation.
No physical memory/I/O, mapping, D0, or chipset condition in
this path. The event is the existing exact single-byte private
model read/write, including image/latch effects and backing fault
invalidation. Scope and lifetime are rechecked before/after event
and before success. Distinct NATIVE_RETIRED represents verified
native-shaped frame publication; TERMINAL never authorizes retry.
The native service/serialized scope binding into the real VDD
hook is still pending. Host tests run the same native client
transaction with native-shaped frame/PTE mocks and real model
images for IBM VGA and ET4000AX. This is not a production V86
guest runtime demonstration.

PALRET refactored to use shared completion with its own isolated
event (same exact sequence, no physical D0 access). Protocol is
0273 because the built probe source changed; the actual native
evidence is v0272. No repeat native test requested for this
refactor. The production physical-owner page callback remains
DIRECT-only; do not treat MEDIATE as ready merely because we
can retire one native instruction in a controlled diagnostic.

## Next step

Work on the live physical-owner byte/latch/scratch transaction
while preserving the exact hidden latch state and original
clean scratch ledger. Keep the real hardware address projection
in reusable VGA-family backend and board-specific extension
decoder, separate from Windows client/frame logic. Use exact
qualified aperture access and actual canonical-row evidence
for the final four plane bytes of any scratch-row write. Do not
reserve capacity, assume access to arbitrary B800/packed latch
routes, or add Tseng-special rules. Then integrate the private
and live owner native entries with real scheduler/PM alias scope
and qualify a meaningful native VDD milestone, using natural
video aperture ownership, never D0/EMMExclude in production.
Separately audit native selected-VDD init phases. User can remove
the diagnostic and exclusion/restore original CONFIG.SYS now.
