# v0288 — first actual display initialization reaches A000 page hook

## Native observation (v0287)

User screenshot **60:A0 gggGgGgG-rrrrrrRr** identifies terminal
refusal in the replacement VDD's Hook_V86_Page callback, page
A0h = physical VGA aperture A0000h, after most recent control
15h (Begin_PM_App). Red 02h = terminal failure. This proves
the application-notification blocker is passed and the actual
hook is exercised. Fresh BOOTLOG(3).TXT is 779 bytes, unlike
the prior stale PET4K31 log. It loads stock vga.drv, GDI.EXE,
then USER.EXE, completes keyboard and mouse initialization,
and ends with INIT=Display followed by DISPLAY.drv LoadSuccess.
INITDONE=Display is absent. Windows has not completed display
initialization; no working desktop or DOS handback proven.

The old 60:A0 cannot distinguish ingress, scheduler/platform
scope, physical owner, layout/scratch admission, map service
failure, PTE readback or unsupported instruction completion.
Do not grant raw PM pages or treat this as evidence that a
particular chipset is broken. The native boot has reached a
new, real data-plane boundary rather than another missing
control/service number.

## Native contract and diagnostic partition

Microsoft Windows 3.0 DDK Virtual Device Adaptation Guide,
Hook_V86_Page (chapter 28), PhysIntoV86 (chapter 19),
Get_VMM_Reenter_Count (chapter 29):
https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/

Hook receives the fault page number in EAX and VM handle in
EBX, not CR2 or an assumed client frame in EBP. PhysIntoV86
maps the selected VM's physical device pages and reports
success/failure; resulting PTE attributes include present,
user and writable. Reentry can occur from faults and interrupts;
a reentrant VMM is not general permission to call nonreentrant
VMM services. These interface facts motivate recording actual
failure evidence without relaxing any admission condition.

Retain the route's first failing decision: input/binding,
control phase, native registration, scope provider, scheduler
reentry/current, platform exclusive scope, producer/map,
VM resolution, page classification, physical owner, chipset
layout/scratch admission, direct-map audit or native retire.
The notification remains terminal exactly as before. The
fence records the already-read mismatching PTE and whether
it was the current low alias or an actual VM high alias.
No extra PTE request, register readback, mapping, port grant,
capture, or instruction retirement; no new diagnostic memory.
The pure diagnostic encoder converts evidence into the existing
ISABugger displays. Nontraced build has no trace output.

| Display | Meaning |
|---|---|
| 70:pp | Native page ingress rejected, page pp |
| 71:pp | Native page ingress exit poisoned, page pp |
| 72:01 | Invalid range, busy or invalid input |
| 72:02 | Missing/failed/inconsistent route binding |
| 72:03 | Native control phase not START_SYSTEM |
| 72:04 | Native registration not live |
| 72:05 | Missing platform scope callback |
| 72:06 | Nonzero Get_VMM_Reenter_Count |
| 72:07 | Actual current handle does not match hook VM |
| 72:08 | Platform exclusive scope rejected |
| 72:09 | Producer not drained |
| 72:0A | Logical video map not ready |
| 72:0B | VM absent from registry |
| 73:rr | Page classification refused (PAL_Win31PageResult) |
| 74:pp | Physical owner context refused, page pp |
| 75:aa | Owner admission refused (00 unproven, 02 mediate without native retirement route, 03 blocked) |
| 76:rr | Native retirement refused (PAL_Win31PageResult) |
| 77:rr | Direct-map fence refused before mutation (PAL_VddFenceResult) |
| 78:rr | Direct-map mutation attempted but unsuccessful |
| 79:rr | Direct-map fence failed after successful native modification |
| 7A:dd | Pre-map high alias PTE mismatch |
| 7B:dd | Pre-map low alias PTE mismatch |
| 7C:dd | Post-map high alias PTE mismatch |
| 7D:dd | Post-map low alias PTE mismatch |

For 7A..7D detail dd: upper 5 bits are page index within
A0..BF; low 3 bits are the observed PTE access flags
(present, writable, user in increasing bit order).
Example 7C:07 = post-map high A0 has access flags 7 yet
did not match the required PFN. 7B:F9 = premap low BF flags
1. Full observed PTE is retained in report, not transmitted
over a fictitious extended debug channel. Failure to copy
PTEs in the first place uses 77..79 with readback error.
The green/control LED bank remains unchanged. No new VMM
services allowed after a failed proof.

## Validation and next native run

Existing VGA and ET4000AX selected routes prove no policy
change. Inject repeated-present target, nonzero reentry,
refused scope, pre-map low-alias leak, native unsuccessful
map, post-map bad high and low PFN; check exact status bytes,
no retries/extra maps, quarantine after attempted mutation.
Also preserve unproven/blocked admission and all existing
native retirement/physical owner and session tests.
Native GNU graph and LE pack audits independent. Actual
Watcom compilation and 86Box run not available here.

Apply over v0287, checksum, build/pack same opt-in traced
PALVDBG.386 and install fresh copy. Cold boot WIN /3 /B.
Report status bar and genuinely fresh log if present.
This is a diagnostic checkpoint, not a guessed repair.
If 72:06, investigate actual reentrant context and allowed
VMM calls; do not drop scheduler proof. If 75, investigate
the actual board-independent layout/coverage admission.
If 76, distinguish PM access from the deliberately narrow
V86 retirement path. If 77..7D, investigate the actual VMM
mutation and alias/PFN state before changing policy. If
desktop starts, exit normally, no DOS guests/PM grab.
