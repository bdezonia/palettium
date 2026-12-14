# v0235 — native multi-VM lifetime confirmed; scheduling observation

## Native v0234 result

The three user reports are preserved verbatim as
handoff/evidence/v0234-native-OBS1.TXT, OBS2.TXT, OBS3.TXT.
All reply banks returned the expected 504Fh/0234h signature with
a common epoch on the first read attempt. This is the first native
confirmation of the multi-page LE format and actual Watcom-built
shared C89 owner/registry/observer/query path.

| Field | OBS1 | OBS2 | OBS3 |
|---|---:|---:|---:|
| Epoch | 14 | 23 | 30 |
| Seen bitmap | 0020E38F | 0020E38F | 0020FF8F |
| Flags | 7 | 7 | 7 |
| Created | 1 | 2 | 2 |
| Initialized | 1 | 2 | 2 |
| Stopped | 0 | 0 | 1 |
| Destroyed | 0 | 0 | 1 |
| Normal terminations | 0 | 0 | 1 |
| Registered guest VMs | 1 | 2 | 1 |
| Current handle | 80763000 | 80800000 | 80800000 |
| Current generation | 2 | 3 | 3 |
| Last generation | 2 | 3 | 3 |
| Native stage | 3 | 3 | 3 |
| Suspends | 2 | 5 | 6 |
| Resumes | 2 | 4 | 6 |
| Missed | 0 | 0 | 0 |
| Refused | 1 | 2 | 3 |
| Unexpected hardware | 0 | 0 | 0 |

Flags 7 in all reports mean initialized system and querying guest,
no video grants. Two concurrently registered DOS VMs, distinct
handles/generations, and proper stop/destroy with surviving identity
unchanged are native-proven. Actual handle recycling was not observed
(and not required here). The reader accurately reported REGISTRY
INCOMPLETE because of the strict refusal count, not a failed loader,
hook, registry create, initialization, stop or destroy. No new
video ownership, backing, capture or trap behavior is implied.

The epoch arithmetic gives useful clues, not exact event identities.
OBS1: seven successful initialization messages, four accepted
scheduling messages, one refusal, two newly seen non-lifecycle
bits = 14. OBS2 delta 9: three guest creation messages, five
accepted scheduling messages, one refusal. OBS3 delta 7: three
termination messages, three accepted scheduling messages, one
refusal. Successful creation/teardown and zero misses are strong
evidence that the old scheduling gate may be too strict, but
the original reports cannot identify the refused control messages.
Do not claim they prove a specific ordering.

## Separate scheduling notice from lifecycle state

Windows VMM defines VM_Suspend and VM_Resume as scheduling controls,
distinct from VM creation/termination and device focus. See publicly
available MS Windows 3.0 DDK Virtual Device Adaptation Guide §17.4.2,
https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/ .
The DDK describes suspend/resume transition sequencing, but does
not establish the exact events in these v0234 native reports.
The earlier v0232 bitmap already showed Resume without Suspend.

The v0233/v0234 diagnostic refused a known VM's suspend unless
initialized and not already suspended, and resume unless initialized.
That observation rule was unnecessarily coupled to the init stage;
neither the rule nor its refusal had a video grant effect or vetoed
actual VMM scheduling. v0235 records every scheduling notice
for an existing attached identity, and keeps the last scheduling
hint independent of the native init/critical/termination handshake.

- For attached, critical, initialized or terminating stages, update
  the observer's suspended hint. Count notices, not unique transitions.
- For already stopped entries, count and record late scheduling notices,
  but leave their stopped state and cleared suspended hint intact.
- Unknown/destroyed identities still count as missed. Duplicate/out-of-
  order init, incorrect system identity, etc. still count as refused.
- No scheduling event calls RG_VideoVm ready/resume/select or publishes
  any image, starts a producer, or changes common registry state.
  Even a resume after stop cannot grant access.
- Count and explicitly record all scheduling notices that would break
  the v0234 stage/duplicate-suspend check in the current observational
  state. This is not an exact replay of the v0234 rejected history:
  recording previously ignored events can change a later hint.
  No claim that all such notices are appropriate for the future VDD.

The common registry, ownership/mapping gates and production drivers
are unchanged. Do not carry this observer's relaxed notice bookkeeping
into production readiness or scheduling authority.

## Bounded chronological diagnostic notes

PALOBS's new protocol version is 0235h; replace both its VxD and
DOS reader. PALQ32/PALVMM are untouched. Old PALOBS pairs remain
available from the v0234 source archive. First seven banks are
unchanged. Bank 7 reports unusual scheduling count, total diagnostic
notes and retained notes. Each of the last eight notes uses two
banks; last eight chronological entries are retained, older entries
are explicitly counted as not retained. Empty slots are all zero.

A note records the actual pre-event native stage, prior suspended
hint, and current system identity bit, message, outcome (SCHEDULING,
REFUSED or MISSED), full generation and raw EBX handle for VM-specific
messages, and control epoch. Generation zero means unknown identity.
Never retain an entry pointer across destroy. For non-VM-specific
control messages no EBX identity is claimed. Device_Init records
the observed handle on failure. Each structural refusal or miss
is still separately counted and noted. The DOS reader validates
note counts, chronology, stage/reason/identity consistency,
zero unused records, and the common report epoch. More than
eight notes does not silently erase the count of earlier notes.

Counts of ordinary lifecycle events and genuine failures retain
their meaning. A PASS with unusual scheduling notes means the
observer's identity/lifetime invariants hold, **not** that the
future VDD should blindly accept all of those messages as valid
video readiness transitions.

The same native-proven multi-page packer remains in use; only its
probe-specific zero-state extent (484, previously 348 bytes) and
description change. Watcom compile-time state and client-frame
checks remain, with the same original native control wrapper.
The new state fits comfortably within a page alongside the DDB.
No actual Watcom build performed here; if its linked shape differs
the packer still refuses to produce an installable file.

## Native test — one final report

Native v0234 already qualified the two-VM identity/stop/destroy
sequence. No need for three new intermediate reports. Apply v0235
over v0234 and build:

    sh windows/win31/vxd/build-observe.sh
    sh dos/build-vmm-observe.sh

If packing fails, send build output and PALOBRAW.386, not the
old packed file. Do not install linked RAW. Exit Windows, back up
SYSTEM.INI/snapshot, replace BOTH PALOBS.386 in C:\WINDOWS\SYSTEM
and PALOBS.EXE in C:\. Keep the single experimental entry:

    device=C:\WINDOWS\SYSTEM\PALOBS.386

Remove previous experimental VxD entries if any; never alter
display=VDDTLI4.386, 386grabber=V7VGA.3GR, installed display driver.
Boot Enhanced. Open prompt A, leave open; open separate prompt B.
Close A normally, return to B and run:

    C:\PALOBS.EXE C:\OBS5.TXT

Send only OBS5.TXT. It should contain the lifetime counts,
and any scheduling/refusal/miss notes with exact stages and
generations. If A hasn't completely shut down, allow it to close
and rerun the same command. Exit Windows and remove the experimental
line afterwards. This is a focused sequencing test, not another
loader or Standard-mode experiment.

## Next architecture boundary

v0234 already established the native lifetime and multi-page
build boundary. The next independent VDD development step can
use the established registry/identity model; the observer's five
static identity tokens are not production backing storage.

The production adapter must separate VM resource attachment
from the allocation of complete independent VGA/SVGA saved
images, publish only after a qualified snapshot exists, revoke
access before suspend/stop and physical transfer, and release
only after route revocation, callback unbinding and lifetime
completion. System VM init and guest VM init describe native
readiness, never grant actual image access alone. First design
and qualify platform allocation/residency plus initial system
snapshot, using shared C89 registry/mapping/backend logic.
Do not implement independent video ownership by extending the
OEM VDD private ABI or adding VESA/chipset exceptions.

## Validation

Full main and standalone host suite exit zero, 298 PASS lines.
Final focused strict C89 tests check scheduling during partial creation,
termination and after stop; no grants, no stopped reacquisition,
unknown identity misses, real lifecycle refusals, exact notes and
generation tags, ring rollover/chronology, zero unused note bank
fields, note category/count correspondence, raw report decoding
and invalid bank rejection. Focused ASan/UBSan passes and five
multi-page packer tests with new state extent pass. GCC freestanding
i386 compile checks 484-byte state and 16-byte note, with 4,963
bytes code/constants and no undefined symbols in the core link.
This is a host size check, not a native Watcom build.
