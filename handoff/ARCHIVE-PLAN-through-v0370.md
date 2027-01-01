# v0370 PALPM text observation

Read [v0370](HANDOFF-v0370.md). Check mapping qualification and VM event delivery before expanding capture.

# v0369 Timer capture

Read [v0369](HANDOFF-v0369.md). Verify the three transient rows without DOS idle or keyboard polling.

# v0368 BIOS status polling

Read [v0368](HANDOFF-v0368.md). Verify transient direct text output in the foreground and background delivery. Pure computation without keyboard polls remains open.

See [v0367](HANDOFF-v0367.md) for the WATCH marker fix.

# v0366 DOS idle observation

Read [v0366](HANDOFF-v0366.md). Confirm idle delivery and marker output before choosing a capture source for busy applications.

# v0365 Timed cooperative DOS updates

Read [v0365](HANDOFF-v0365.md). Check foreground DOS and background Win16 delivery before moving to automatic capture.

# v0364 Viewer refresh diagnostics

Read [v0364](HANDOFF-v0364.md) for the viewer-only update.

# v0363 Refresh on activation

Read [v0363](HANDOFF-v0363.md) for the viewer-only update.

# v0362 DOS text snapshot

Read [v0362](HANDOFF-v0362.md) for the cooperative V86 to Win16 test.

# v0361 Standalone PM provider

Read [v0361](HANDOFF-v0361.md) before running the separate VxD.

# v0360 Win16 local register bridge

Read [v0360](HANDOFF-v0360.md) before selecting a live VDD endpoint.

# v0359 Protocol check and repeated blocks

Read [v0359](HANDOFF-v0359.md) before selecting a native transport.

# v0358 Changed text blocks

Read [v0358](HANDOFF-v0358.md) before working on the matched provider.

# v0357 Complete frame receiver

Read [v0357](HANDOFF-v0357.md) and [v0356](HANDOFF-v0356.md) before selecting a bulk transport.

# v0356 Private frame queries

Read [v0356](HANDOFF-v0356.md) before developing the matched Win16 reader.

# v0355 Paint context

Read [v0355](HANDOFF-v0355.md) before connecting the VDD transport.

# v0354 Shared Win16 returns

Read [v0354](HANDOFF-v0354.md) and [v0353](HANDOFF-v0353.md) before continuing.

# v0353 Win16 callback viewer

Read [v0353](HANDOFF-v0353.md) before wiring the native paint context.

# v0352 Grabber stack evidence

Read [v0352](HANDOFF-v0352.md). Compare the retail 3.10 report before writing any callback signatures.

# v0351 VGA.3GR exports recorded

Read [v0351](HANDOFF-v0351.md) before investigating the paint parameters.

# v0350 Win16 GDI viewer

Read [v0350](HANDOFF-v0350.md). Inspect the viewer report before choosing grabber exports.

# v0349 Frozen text rendering

Read [v0349](HANDOFF-v0349.md) before connecting the Win16 grabber.

# v0348 Mapped display delivery

Read [v0348](HANDOFF-v0348.md) before investigating the frozen frame and grabber handoff.

# v0347 Isolated page retries

Read [v0347](HANDOFF-v0347.md) and review both mapping cycles and teardown.

# v0346 Private B800 RAM mapping

Read [v0346](HANDOFF-v0346.md) before planning native mapping validation.

# v0345 Private text page transfer

Read [v0345](HANDOFF-v0345.md) before adding mapping and revocation.

# v0344 Private guest V86 context checks

Read [v0344](HANDOFF-v0344.md) before changing guest memory access.

# v0343 Controlled V86 page faults

Read [v0343](HANDOFF-v0343.md) and compare all four PALRET samples before changing guest policy.

# v0342 Private guest system clock

Read [v0342](HANDOFF-v0342.md) and [v0340](HANDOFF-v0340.md) before continuing V86 fault qualification.

# v0341 Private guest modification time

Read [v0341](HANDOFF-v0341.md) for the outstanding clock and execution-context checks.

# v0340 Guarded private text access

Read [v0340](HANDOFF-v0340.md) before qualifying native fault provenance.

# v0339 — Private guest platform

Read [v0339](HANDOFF-v0339.md) before implementing private page retirement.

# v0338 — Early VM resume

The v0337 observation is complete. Read [v0338](HANDOFF-v0338.md) before composing the guest platform.

# v0337 — Native VM enumeration

Collect [PALDISP.TXT](HANDOFF-v0337.md) with /LIFE before changing the v0336 lifecycle policy.

# v0336 — Guest roster transitions

Read [v0336](HANDOFF-v0336.md) before qualifying native lifecycle boundaries.

# v0335 — Guest BIOS safeguards

Read [v0335](HANDOFF-v0335.md) before implementing guest platform lifecycle handling. The v0334 report is complete.

# v0334 — Consolidated diagnostics

Use one [PALDISP /ALL run](HANDOFF-v0334.md) in place of the separate v0333 test.

# v0333 — Second BIOS video range

Collect [PALDISP.TXT](HANDOFF-v0333.md).

# v0332 — Guest startup cursor

Collect [PALDISP.TXT](HANDOFF-v0332.md).

# v0331 — Two DOS windows

Collect [PAL331.TXT](HANDOFF-v0331.md) before extending the native probe.

# v0330 — Switched BIOS writes

Read [v0330](HANDOFF-v0330.md) before qualifying native instance ownership.

# v0329 — BIOS instance registration

Read [v0329](HANDOFF-v0329.md) before modeling guest access to switched instances.

# v0328 — BIOS instance data

Read [the retail VMM and VGA findings](HANDOFF-v0328.md) and collect PAL328.TXT before choosing the guest BIOS access rule.

# v0327 — verify a locked system page

Collect the [v0327 report](HANDOFF-v0327.md) and check normal Windows shutdown before adopting the lock in a guest-capable driver.

# v0326 — compare guest, system and low BIOS mappings

The v0324 run returned code 5 at all stages. Collect [PAL326.TXT](HANDOFF-v0326.md) to isolate the absent mapping.

# v0324 — Windows 3.1 BIOS page observation

Collect [PAL324.TXT](HANDOFF-v0324.md) before choosing the guest BIOS installation boundary.

# v0323 — guest BIOS video data

Run the [v0323 guest initialization check](HANDOFF-v0323.md), then verify page-zero mappings at native VM_Critical_Init.

# v0322 — private VGA and ET4000AX guest bindings

Check the [resident guest adapters](HANDOFF-v0322.md), then address guest BIOS video data at critical initialization.

# v0321 — DOS guest video backing

The paired timer passed. Check [guest page release recovery](HANDOFF-v0321.md), then bind the board-specific private guest model to the resident session.

# v0320 — qualify independent native VM timers

Run the [two-timer DOS-window test](HANDOFF-v0320.md) in the stock-VGA clone. Then advance the native DOS guest lifecycle and private backing.

# v0319 — native ordinary timer binding

The shared session handles ordinary and early deadlines. The next step is to bind native timers for both intervals to a guest-capable configuration. See the [v0319 handoff](HANDOFF-v0319.md).

# v0318 — qualify the fourth status poll

Run the [v0318 DOS-window test](HANDOFF-v0318.md) using the existing stock-VGA clone. The v0317 timed delivery passed on screen.

# v0317 — qualify native VM-time expiry

The v0316 shell completion passed in the Windows 3.1 DOS window. Use the [v0317 handoff](HANDOFF-v0317.md) for the timer-to-shell test.

# v0316 — collect a Windows shell completion

Run the [PALDISP DOS-window test](HANDOFF-v0316.md) in a stock-VGA clone. Then integrate the native VM-time/poll inputs with the frame and event paths.

# v0315 — native delivery for a windowed DOS guest

Page-zero comparison and matched acknowledgment are host-tested on both boards. Next connect the native VM timer, keyboard poll, shell event and completion. See the [v0315 handoff](HANDOFF-v0315.md).

# v0314 — detect changes after a windowed DOS update hint

See the [v0314 handoff](HANDOFF-v0314.md). The two trigger paths share one pending check. Next connect the check to real guest state and display-change delivery.

# v0313 — deferred windowed DOS check

The lab now handles the full-screen case. Continue from [v0313](HANDOFF-v0313.md) with the per-VM timer, keyboard-poll shortcut and matched change delivery. Keep the v0309 native baseline installed.

# v0312 — retail Check_Update_Soon comparison

Both callers and the stock display-change path match the DDK sample. See the [retail comparison](../docs/v0312-retail-update-soon.md) and [handoff](HANDOFF-v0312.md).

# v0311 — windowed DOS change checks

The [caller contract](../docs/v0311-check-update-soon.md) identifies the keyboard and mouse call sites. Resume at [the v0311 handoff](HANDOFF-v0311.md).

# v0310 — qualify the shared Win3.1 VDD service contract

Use the [v0310 handoff](HANDOFF-v0310.md). The two system-only native exit
comparisons are complete. Continue with Check_Update_Soon and the matched
display/grabber contract before qualifying DOS VM switching.

# v0309 — test blanked B800 admission and mouse movement after exit

Follow the [v0309 test](HANDOFF-v0309.md). Capture the pre-mouse status,
then test mouse movement if the VDD reports clean handback. The owner
runs the full suite locally.

# v0308 — collect the precise B800 state

Follow [the one-run procedure](HANDOFF-v0308.md). The owner runs full
regressions locally. Use focused checks during development.

# v0307 — test the A000 font page on exit

The native v0306 DOS qualification passed and Windows reached the desktop.
The exit trace completed its text reset, lost ownership tracking on AC16
and refused the font page. Run the [v0307 test](HANDOFF-v0307.md).
Record the status at the prompt and whether DOS survives idle and mouse input.

# v0306 — qualify a stable return to DOS

v0305 reached Program Manager and ran VER after exit, then the VM rebooted.
Run the [DOS RETURN and Enhanced-mode handback procedure](HANDOFF-v0306.md).
The [trace analysis](../docs/v0306-desktop-and-text-return.md) records the
first blocked write, the loss at CR3F and the scope of the change.

# v0305 — stock VGA display-driver PM call

The v0304 DOS qualification passed and the Windows trace reached 65:0C.
Run the [v0305 Enhanced-mode desktop and exit test](HANDOFF-v0305.md).
See the [PM contract and status decoder](../docs/v0305-display-address-notification.md).

# v0304 — verify the attribute writes and retry Windows

Use the [v0304 procedure](HANDOFF-v0304.md). One DOS RESET command
checks AC16, AC17 and the subsequent KEY sequence, including VRAM, latches and palette retention.
On PASS continue with one Enhanced-mode desktop and exit test. Use
the status screenshot even if the host serial file remains empty.

# v0303 — resume Windows desktop qualification

The native v0302 DOS report passed both memory and both latch cases.
Follow [the v0303 Enhanced-mode procedure](HANDOFF-v0303.md) with
the stock VGA display and grabber. Record desktop entry and, if it
starts, normal exit with a responsive DOS prompt. The header and Q
record identify the build and first reset outcome on a traced abort.

# v0302 — corrected DOS reset qualification

Follow [the v0302 DOS procedure](HANDOFF-v0302.md). The v0301 native
probe stopped before reset in both modes. The corrected test uses
the existing mode-1 latch snapshot and independently checks all VRAM
bytes. Use PALVCTX.TXT for this step.

# v0301 — DOS reset qualification

Use [the v0301 procedure](HANDOFF-v0301.md). One DOS run checks
the observed reset sequence and CR3F zero write before changing
the owner-map policy. The retained v0300 COM2 data identifies both
the earlier configuration block and the later epoch loss.

# v0300 — startup and DOS handback

Use [the v0300 procedure](HANDOFF-v0300.md) for one Enhanced-mode run.
The latest native result is v0298, red 42h. This corrects the red 82h
transcription in the historical entries below. Look for Program Manager
and a normal exit. On failure, use the host serial trace to identify
the full owner I/O sequence around the first invalidation and page
refusal. v0299 was not run. Preserve mapping checks and use the
evidence for the next batch.

# v0299 — physical CRTC controls

Read docs/v0299-owner-crtc-controls.md. v0298 D5:D5 green 35
red 82 indicates a CR35 OUT of unknown value. BOOTLOG still ends
during display initialization. v0299 verifies exact repeats for
all saved CRTC bytes and rejects alternate-RMW owner initialization.
B5 shows CR35 requested and saved bytes. See v0294 for exit codes.
Host 146 video, 15 native VDD and 3 packer checks passed. Native
desktop and DOS handback remain pending.
On the Watcom host run

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger

After PASS replace only build/vdd-raw/et4k/PALVDBG.386 in the
powered-off disposable backed-up VM's C:\WINDOWS\SYSTEM.
Keep SYSTEM.INI, stock VGA and grabber. Cold boot WIN /3 /B.
If the desktop appears, exit normally without DOS apps or grabs.
Capture both LED banks and hex display. After failure power off
before file access, extract offline or cold boot first. A DOS
prompt alone cannot establish handback. Resume v0300 from results.

# v0298 — sequencer controls

Read docs/v0298-sequencer-controls.md. v0297 D5:C5 green 06
red 82 identifies an SR06 OUT of unknown value. BOOTLOG still
ends at DISPLAY.drv load. Only verified SR06/07 repeats can
retain mapping provenance. 86/87 report requested and prior
bytes, 50/51/52 report blocked SR00/SR01/Misc requests when
there is no retained loss. See v0294 for exit codes.
Host 143 video, 15 native VDD and 3 packer checks passed.
Native boot and normal DOS handback pending.

On the Watcom host run

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger

After PASS replace only build/vdd-raw/et4k/PALVDBG.386 in the
powered-off disposable backed-up VM's C:\WINDOWS\SYSTEM.
Keep SYSTEM.INI, stock VGA and grabber. Cold boot WIN /3 /B.
If the desktop appears, exit normally without DOS apps or grabs.
Capture both LED banks and hex display. After failure power off
before file access, extract offline or cold boot first. A DOS
prompt alone cannot establish handback. Resume v0299 from results.

# v0297 — CR31 owner observation

Read docs/v0297-owner-cr31.md. v0296 C5:D5 green 31 red 82
identifies an active CR31 read. BOOTLOG stops during display init.
The selected ET4000AX model checks a passive owner read and keeps
the sample until the next seed. Only verified identical writes
after a sample qualify. B1:xx green yy means requested vs observed
CR31 bytes. See docs/v0294-owner-key-misc.md for exit codes.
Host 139 video, 15 native VDD and 3 packer checks passed.
Native boot and normal DOS handback pending.

On the Watcom host run

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger

After PASS replace only build/vdd-raw/et4k/PALVDBG.386 in the
powered-off disposable backed-up VM's C:\WINDOWS\SYSTEM.
Keep SYSTEM.INI, stock VGA and grabber. Cold boot WIN /3 /B.
If the desktop appears, exit normally without DOS apps or grabs.
Capture both LED banks and hex display. After failure power off
before file access, extract offline or cold boot first. A DOS
prompt alone cannot establish handback. Resume v0298 from results.

# v0296 — checked CR34 repeat and indexed write evidence

Read docs/v0296-owner-control-write.md. v0295 D5:D5 green 34
red 82 identifies a CR34 write of unknown value. BOOTLOG still
ends at DISPLAY.drv load. Only a verified supported exact repeat
may retain the epoch. B4:xx green yy shows requested and saved
bytes on refusal. Interpret red using docs/v0294-owner-key-misc.md.
Host 137 video, 15 native VDD and 3 packer tests passed. Native
boot and normal DOS handback pending.

On the Watcom host run

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger

After PASS replace only build/vdd-raw/et4k/PALVDBG.386 in the
powered-off disposable backed-up VM's C:\WINDOWS\SYSTEM.
Keep SYSTEM.INI, stock VGA and grabber. Cold boot WIN /3 /B.
If the desktop appears, exit normally without DOS apps or grabs.
Capture both LED banks and hex display. After failure power off
before file access, extract offline or cold boot first. A DOS
prompt alone cannot establish handback. Resume v0297 from results.

# v0295 — physical extension inventory reads

Read docs/v0295-owner-inventory-reads.md. v0294 C5:D5 green 34
red 82 identifies an active CR34 read. BOOTLOG still ends at
DISPLAY.drv load. v0295 verifies original indexed reads against
the seeded ET inventory and checks the selector and Misc. No new
extension writes. C6 means contradiction, C5 unknown. Interpret red
using docs/v0294-owner-key-misc.md. Host 135 video, 15 native VDD
and 3 packer tests passed. Native boot and DOS handback pending.

On the Watcom host run

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger

After PASS replace only build/vdd-raw/et4k/PALVDBG.386 in the
powered-off disposable backed-up VM's C:\WINDOWS\SYSTEM.
Keep SYSTEM.INI, stock VGA and grabber. Cold boot WIN /3 /B.
If the desktop appears, exit normally without DOS apps or grabs.
Capture both LED banks and hex display. After failure power off
before file access, extract offline or cold boot first. A DOS
prompt alone cannot establish handback. Resume v0296 from results.

# v0294 — Misc read within the owner KEY sequence

Read docs/v0294-owner-key-misc.md. v0293 C9:CC green 67 red 82
shows an intervening Misc read and generic shutdown failure.
The latest timestamped BOOTLOG ends at DISPLAY.drv load.
v0294 allows one exact board-qualified read without reopening
the aperture and separates outer shutdown failures. No evidence
yet of the next OUT. Host 133 video, 15 native VDD and 3 packer
tests passed. Native boot and normal DOS handback pending.

On the Watcom host run

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger

After PASS replace only build/vdd-raw/et4k/PALVDBG.386 in the
powered-off disposable backed-up VM's C:\WINDOWS\SYSTEM.
Keep SYSTEM.INI, stock VGA and grabber. Cold boot WIN /3 /B.
If the desktop appears, exit normally without DOS apps or grabs.
Capture both LED banks and hex display. After failure power off
before file access, extract offline or cold boot first. A DOS
prompt alone cannot establish handback. Resume v0295 from results.

# v0293 — physical KEY re-enable and exit detail

Read docs/v0293-owner-key-sequence.md. Native v0292 D5:BF green 03
red 82 identifies an ET KEY prefix and terminal failure. BOOTLOG(10)
ends at DISPLAY.drv load, identical to possibly stale (9). No evidence
yet of the next port. v0293 requires a checked active A0 suffix,
keeps pages closed during the pair and traces shutdown stages.
Host 132 video, 14 native adapter and 3 packer tests passed.
On the Watcom host run

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger

After PASS replace only build/vdd-raw/et4k/PALVDBG.386 in the
powered-off disposable backed-up VM's C:\WINDOWS\SYSTEM.
Keep SYSTEM.INI, stock VGA and grabber. Cold boot WIN /3 /B.
If the desktop appears, exit normally without DOS apps or grabs.
Capture both LED banks and hex display. After failure power off
before file access, extract offline or cold boot first. A DOS
prompt alone cannot establish handback. Resume v0294 from results.

# v0292 — inactive CRTC writes

Read docs/v0292-inactive-crtc-writes.md. Actual v0291 D8:B4 green
0F red 82 identifies the inactive selector OUT and a terminal failure.
BOOTLOG(9) still ends during display init. v0292 checks actual Misc
and active selector after inactive writes, retaining the data fence.
Host checks passed. Native startup and DOS handback remain open.

On the Watcom host run

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger

After PASS replace only build/vdd-raw/et4k/PALVDBG.386 in the
powered-off disposable backed-up VM's C:\WINDOWS\SYSTEM.
Keep SYSTEM.INI, stock VGA and grabber. Cold boot WIN /3 /B.
If the desktop appears, exit normally without DOS apps or grabs.
Capture both LED banks and hex display. After failure power off
before file access, extract offline or cold boot first. A DOS
prompt alone cannot establish handback. Resume v0293 from results.

# Current v0291 checkpoint

Read `handoff/HANDOFF-v0291.md` and `docs/v0291-owner-observation-and-handback.md`.
Actual v0290 7E:A0 green 05 red 02 confirms previously seeded
epoch invalidated by subsequent observation before direct map.
BOOTLOG(8) unchanged; unexpected reboot copying after fatal exit.
Use disposable VM and cold restart before file access after failure.
Qualified passive inactive CRTC / active CR22 reads now distinguish
from unknown event, with real Misc/selector check. Both boards
pass; unknown/contradictory reads still invalidate and fence.
C1..C8/D1..D8 trace identifies causal port/index; red upper bits
record independent actual exit result. Same PALVDBG.386 and INI,
same build/pack and WIN /3 /B. Screenshot before cold restart,
fresh log only if safely available. Resume v0292.

# Current v0290 checkpoint

Read `handoff/HANDOFF-v0290.md` and `docs/v0290-owner-map-publication.md`.
User verified MAP symbol and installation of v0289. Native 75:00
green 15 red 02 with BOOTLOG(7) byte-identical to (5),(6). Do not
repeat stale-binary checks. The layout trace was unavailable.
Fix actual swallowed required owner-map seed result: one fenced
restore transaction, positive route and page provenance gates.
Fault-injected seed and lost-shadow host tests pass on both boards.
4C seed refusal, 4D route epoch status, 7E:page plus green epoch
reason, E0..FF layout details. Actual cause and desktop unproved.
Keep PALVDBG.386 and SYSTEM.INI names/settings unchanged.
Fresh same build/pack and cold boot WIN /3 /B. Resume v0291
from actual trace.

# Current v0289 checkpoint

Read `handoff/HANDOFF-v0289.md` and `docs/v0289-inactive-vga-apertures.md`.
Actual v0288 75:00, green 15, red 02 and recovered SYSTEM.INI
with fresh 779-byte BOOTLOG(5).TXT narrow failure to physical
owner layout admission, before the map service. Shared qualified
inactive aperture blocks now return EMPTY while remaining tracked
in the exposed mask, and future layout changes are fenced or
reprojected. Both chipset suites pass. Unknown layout continues
to refuse; E0..FF diagnostic contains exact page and standard
shadow fields. No new guest byte semantics or ownership policy.
Keep original PALVDBG.386, no INI or other naming changes.
Fresh same traced build/pack, cold boot WIN /3 /B and report
status screenshot and fresh log if available. Continue v0290.

# Current v0288 checkpoint

Read `handoff/HANDOFF-v0288.md` and `docs/v0288-native-page-failure-evidence.md`.
Fresh actual v0287 trace 60:A0, green 15 red 02 and 779-byte
BOOTLOG reaches USER display init using stock VGA, no
INITDONE=Display. Previous control blocker passed. Old
generic page trace does not locate failed scope, owner,
layout, direct map/PTE, or retirement. Preserve actual
refusal and already-read PTE witness; use trace 70..7D
table for precise cause. No altered grants or extra reads.
Both selected boards injected failure regressions.
Fresh traced PALVDBG.386, same configuration, cold boot
WIN /3 /B, report full status bar and genuinely fresh log.

# Current v0287 checkpoint

Read `handoff/HANDOFF-v0287.md` and `docs/v0287-pm-app-notifications.md`.
Newly installed v0286 actual trace 15:15, green 15 red 02:
Begin_PM_App control unhandled. Prior repeated 68:02 was
confirmed stale installed binary by direct LE inspection.
Handle begin/end PM app notices without confusing apps with
VMs. Begin qualified system lifetime, otherwise application
veto; End has no per-app state to release. No new owner,
mapping, hardware action, or PM API access. Paired notices
tested on both selected boards/entry shapes. Continue same
native traced build/pack and fresh VDD, move old BOOTLOG
aside, cold boot WIN /3 /B. Report actual next trace/log.
No DOS app or grab tests before desktop/handback.

# Current v0286 checkpoint

Read `handoff/HANDOFF-v0286.md` and `docs/v0286-system-only-grab-registration.md`.
Native v0285 trace 68:02, green 03 red 02, later black-screen
exit: VDD_Get_GrabRtn execution refusal. Correct no-input
registration, actual permanent lab callback that explicitly
declines all unsupported captures (no DOS VM/VMDA consumer).
Keep actual sole-system/lifetime/live-runtime proof; no
hardware side effects and no grabber claim. 69:nn separates
runtime gate refusal from 68:nn execution refusal. Native LE
packer verifies callback bytes and exact pointer fixup.
Rebuild/pack fresh traced PALVDBG.386, same INI, cold boot
WIN /3 /B. If failure report full status bar; otherwise exit
normally without DOS apps/hotkey grab. No UMB or probe.

# Current v0285 checkpoint

Read `handoff/HANDOFF-v0285.md` and `docs/v0285-native-entry-video-state.md`.
v0284 actual trace 47:12, green 03, red 02: Sys_VM_Init reached
stable graphics-mode BDA but text-only preflight refused it.
WIN.COM logo precedes WIN386. System snapshot now mode-independent
(opaque BDA, actual register/VRAM capture, all existing hardware
gates) while DOS text seed remains independently qualified.
Recheck BDA before first map publication. Restore VMM entry
snapshot, not assumed pre-WIN text state. Native DOS handback
must be verified. Test both selected boards and text/graphics
entry, changed BDA refusal. Continue same traced PALVDBG.386
build/pack and native boot; keep logo and report full status
bar or desktop plus normal DOS exit. No D000 or separate probe.

# Current v0284 checkpoint

Read `handoff/HANDOFF-v0284.md` and `docs/v0284-startup-cursor-services.md`.
User's actual v0283 trace 63:03, green 01, red 02 identifies terminal
VDD_Hide_Cursor refusal during Device_Init broadcast. Correct shared
cursor metadata startup admission for exact creating system lifetime
without granting access or bypassing scope. Distinguish further service
refusals via 66 (ingress), 67 (admission/scope), 68 (execution).
Repeat same real native lab boot after rebuilding and packing with
--trace-isabugger, replacing fresh PALVDBG.386. No INI changes or
memory reservations. Resolve actual next blocker.

# Current v0283 checkpoint

Read `handoff/HANDOFF-v0283.md` and `docs/v0283-native-boot-trace.md`.
Confirmed stock VGA baseline and sole selected PALVLAB replacement:
splash shows, immediate exit, no new BOOTLOG. New explicit lab-only
ISABugger trace in the actual VDD, with first terminal refusal
preserved through shutdown. Build/pack both with --trace-isabugger;
enable emulator card, use only PALVDBG.386 as [386Enh] display.
Report complete status bar before reset; fix actual blocker.
No D000 probe, no relaxation of startup/ownership or service policy.

# Current v0282 checkpoint

Read `handoff/HANDOFF-v0282.md` and `docs/v0282-native-vdd-pack.md`.
User's real native ET4K v0281 raw link passes. Replacement packer
validates raw native MAP and DDB, materializes BSS and preserves all
176 fixups (77 wide) in 22-file-page PALVLAB.386. Actual raw and
packed audit evidence recorded; loader/runtime still unqualified.
First disposable system-only ET4000AX 1 MiB boot with standard VGA
display/grabber baseline, replace only [386Enh] display=PALVLAB.386.
No raw install, old gate spoofing, DOS VMs or D000 probe. Resolve
actual boot evidence, then native matched PM/display/grabber/services
and teardown/guest policy.

# Current v0281 checkpoint

Read `handoff/HANDOFF-v0281.md`. Actual Watcom v0280 ET4K raw link
reached WLINK but failed on trailing-underscore memory symbols.
v0281 matches the callers' string.h declarations and explicitly uses
32-bit Watcom's register ABI on the four resident memory primitives.
No external CRT dependency or change to -ecc bridge flags. GNU graph
regression now checks header-dependent linker decoration. Retry raw
Watcom link as below; obtain raw image and map or error output.
DO NOT INSTALL. No change to v0280 architectural roadmap.

# Current v0280 checkpoint

Read `handoff/HANDOFF-v0280.md` and `docs/v0280-native-system-lab.md`.
Actual selected native single-system platform and board profiles, callback
provenance and sole system roster scope, native allocator/frame services,
real owner startup/page/I/O, DOS VM veto, checked original firmware VRAM
and video BDA shutdown restore. Conditional clean lab assumptions; actual
native PM and hardware remain unqualified. Strict native GNU graphs now
only lack real Check_Update_Soon. Explicit lab mode has fully resolved
GNU graphs with terminal diagnostic refusal of the unsupported ordinal.

Required next native evidence on user's Watcom host:
`python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab`
Send build/vdd-raw/et4k/PALVRAW.386 and PALVRAW.MAP, or build errors.
DO NOT INSTALL. Inspect raw native extent, DDB export/data/fixups, build
and verify replacement LE compat packer, then first disposable system-
only boot. Essential matched PM/ring0 services, grabber and multi-VM
behavior still remain. No repeat D000 probe.

# Current v0279 checkpoint

Read `handoff/HANDOFF-v0279.md` and `docs/v0279-selected-entry-pm.md`.
Selected native entry owns resident contexts; binds runtime, service and
PM gateway exactly once at Sys_Critical_Init before resource claims.
PM callback has checked common CRS transport with exact GPR/CF reply,
not a completed matched API. V86 entry absent for this PM-only candidate.
Shared raw-link manifest/recipe and both GNU 32-bit graphs have precisely
two unresolved symbols, actual `_pal_vdd_platform_config` and
`PAL_VDD_CHECK_UPDATE_SOON_SVC`. The real selected platform remains
substantive work. Next implement native selected scope and board binding,
essential real PM/service policy, shutdown and raw LE audit/pack, followed
by actual first system-only boot, then guest lifetime/focus testing.
No fake provider, installable VDD or repeat D000 test.

# Current v0278 checkpoint

Read `handoff/HANDOFF-v0278.md` and `docs/v0278-session-services.md`.
Runtime now integrates firmware-derived guest seed, full per-VM backing,
verified BIOS/ready and visibility lifecycle, suspend/stop/destroy, exact
generation cancellation and recycled handle isolation. Explicit unavailable
text seed permits system-only bootstrap (DOS creation veto). Actual native
PG_SYS provider and 13 documented ring-0 entry bridges with verified
register envelope and explicit platform providers. Full 32-bit C/assembly
GNU relocatable graphs for VGA/ET4K have exactly six unresolved symbols:
three selected resident globals, PM/V86 API and CHECK_UPDATE_SOON.
Do not use dummy implementations. Next selected platform scope and real
public/PM contract, shutdown/terminal disposition and native LE link, then
first system boot. No installable VDD or repeat D000 probe at this stage.

# Current v0277 checkpoint

Read `handoff/HANDOFF-v0277.md` and `docs/v0277-selected-runtime.md`.
Shared startup composition now joins control/resource claim, resident backing
and system capture/replay, map and native port/page/switch routes; page hook
C dispatcher supports qualified DIRECT, MEDIATE and private V86 routes.
Early claim no longer assumes system identity before Device_Init. Host tests
on both VGA-family models; actual isolated PALRET v0272 PASS stands.
Next selected board/native proof composition, Win3.1 public VDD service and
PM/V86 contract, lifecycle and terminal disposition, real audited LE link,
then first system boot. No installable VDD yet; do not repeat D000 probe.

# Current v0276 checkpoint

Read `handoff/HANDOFF-v0276.md` and `docs/v0276-routed-live-byte.md`.
Shared live owner byte path covers qualified IBM aligned chain4,
ET4K bank-zero and measured nonzero packed, and bank-zero B800
odd/even on both board models. Separate same-device optional
resident B800 byte transport (no UMB or client mapping), unchanged
A000 bulk transfer, exact witness and real latches. Native-shaped
retirement and full capture/replay host tests; actual isolated
v0272 PALRET PASS remains. Next actual native scope, PM aliases,
debug/restart disposition and selected-VDD initialization proof,
then wire guarded routes. Production hook remains DIRECT-only.
No new native or D0 test requested at this checkpoint.

# Current v0275 checkpoint

Read `handoff/HANDOFF-v0275.md` and `docs/v0275-live-native-retirement.md`.
Staged native physical-owner MOV now shares guarded native
client/byte completion with private route. Pure MEDIATE forecast;
exact frame PFNs, code, closure and scope rechecked after VMM
fence and scratch repair before guest byte. Per-store verification
and IP last; terminal map/bus quarantine on attempted live
event failure, including late publication. Host tested both
board models, full latch/witness switch; production native hook
remains DIRECT-only. Next qualify packed/odd-even live routes,
actual native scheduler/PM/debug scope and terminal disposition
and wire the staged routes. Actual isolated v0272 PASS stands;
no new native test or D0 configuration needed now.

# Current v0274 checkpoint

Read `handoff/HANDOFF-v0274.md` and `docs/v0274-live-owner-byte.md`.
Actual v0272 isolated native retirement PASS stays qualified; no
repeat D0 run. Shared live sequential A000 read/write operation,
bounded real latch snapshot and exact scratch-write effect now
host-tested on IBM VGA and independent ET4000 read/write banks.
Full dirty group coverage supported by exact witness; disjoint
pages remain DIRECT, unsafe actual/prospective reach fences.
Win3.1 staged decoded byte entry uses all-VM fence/audited bus.
Next share v0273 native client completion with actual live event
and terminal disposition, then qualified packed/odd-even routes
and real native scheduler/PM-alias/router scope. Production
native page callback remains DIRECT-only. No new native run.

# Current v0273 checkpoint

Read `handoff/HANDOFF-v0273.md`, `docs/v0273-native-client-transaction.md`
and v0267 scratch admission plan. Actual matching v0272 native PALRET
PASS, exact two faults and two retirements, expected DX:AX, real
VMCB/callback and U/S observations. No repeat D0 test; remove
temporary diagnostic/config and return to normal Windows. v0273
extracts reusable Win3.1 native client/frame/byte transaction and
binds staged private native completion to both hardware models
(host checked; not deployed). Next implement real live owner byte/
latch/scratch mediation and then actual native VDD router/serialized
scope. Native owner page path remains DIRECT-only until qualified.

# Current v0272 checkpoint

Read `handoff/HANDOFF-v0272.md`, `docs/v0272-retirement-backing-proof.md`
and v0269 controlled native procedure. Actual v0271 report after
cold reboot proves early global D0 acquisition, retained claims
and hook installation; private backing admission refused (reason 2).
Correct undocumented U/S=0 assumption on PG_SYS and actual client
frame, preserve native pointer/owned handle/alias and access
proofs. Detailed allocation and client/ARM observations. Rebuild
both files (0272), same isolated cold-boot test once; no more
arbitrary upper-memory changes. D0 is test-only, never production.
On native PASS resume shared live owner byte/latch/scratch mediation.

# Current v0271 checkpoint

Read `handoff/HANDOFF-v0271.md`, `docs/v0271-retirement-early-claim.md`
and v0269 controlled native procedure. Real v0270 refusal shows D0
already claimed at Device_Init despite confirmed EMM386 disable and
exclusion. Now reserve at Sys_Critical_Init (global query/assignment/
readback only), verify actual system VM/claims at Device_Init and
guest claim at VM_Init/ARM. No system D0 mapping or access, no late
assignment or other-page search. Rebuild both PALRET files (0271),
same isolated native test once. If early conflict, reconsider the
test route, not safety gates. On PASS resume shared live owner
byte/latch/scratch mediation and separately audit selected VDD phase.

# Current v0270 checkpoint

Read `handoff/HANDOFF-v0270.md`, `docs/v0270-retirement-init-phase.md`
and v0269 controlled native procedure. v0269 native reply valid
but reservation refused before any fault. Correct init-phase
assumption: Device_Init has valid system VM handle; observe
only at Sys_Critical_Init. New distinct claim/query/PTE details
without any safeguard bypass. Rebuild both PALRET files, version
0270, and repeat the isolated test once. On native PASS bind actual
client access to shared private and live byte/latch/scratch mediation.
Audit staged production VDD init assumptions separately.

# Current v0269 checkpoint

Read `handoff/HANDOFF-v0269.md` and `docs/v0269-native-retirement-probe.md`.
PALRET isolated one-shot D0 V86 test is prepared; host frame,
code/PTE, exact write/read retirement, RF and refusal/fault tests.
No native evidence yet: build both new recipes and run the
single controlled disposable Enhanced-mode test, send PALRET.TXT.
Do not force page reservation, do not install unaudited raw VxD.
On native PASS bind actual client access to shared private and
live byte/latch/scratch mediation. No production VDD changes.

# Current v0268 checkpoint

Read `handoff/HANDOFF-v0268.md` and `docs/v0268-v86-byte-completion.md`.
Shared normalized V86 single byte MOV decoder and private-page
completion now exercise real IBM VGA/ET4K image state with exact
IP/register completion, no native hook success. Next qualify the
actual Win3.1 client frame, stable instruction fetch and retirement
using a disposable non-VGA V86 page-hook probe. Then bind a genuine
live owner byte/latch/scratch mediation transaction. No capacity
reservation, no Windows-level chipset rules, no native repeat yet.

# Current v0267 checkpoint

Read `handoff/HANDOFF-v0267.md` and `docs/v0267-prospective-scratch-admission.md`.
Shared prospective coverage admits direct pages only when a clean
scratch group survives. Whole active union across ordinary/bank
OUTs is forecast, unsafe candidates fence before write, and actual
readback is rechecked before guest return. MEDIATE is explicit, not
yet a native success route. Next establish a bounded documented
V86 instruction/access-completion boundary (or qualified alternative)
and genuine live byte/latch/scratch mediation. No reserved capacity,
no chipset-specific Windows rules, no native repeat.

# Current v0266 checkpoint

Read `handoff/HANDOFF-v0266.md` and `docs/v0266-configuration-recheck.md`.
Configuration entry and admitted synchronous-reset release require
fresh fences; mapping/capture blocked until checked requalification.
Base VGA host refresh reads standard mapping fields and restores
selectors; extended profile reset/configuration deliberately blocked
without qualified extension proof. Next prioritize shared prospective
scratch admission at page grant and mapping/bank OUT, followed by
transparent mediation for full-capacity DOS. No native repeat.

# Current v0265 checkpoint

Read `handoff/HANDOFF-v0265.md` and `docs/v0265-ordinary-layout-transition.md`.
Shared owner reachability previews ordinary standard-register changes;
real VMM fence closes any now-unsupported exposed pages BEFORE OUT,
retaining old dirty-row history and remapping the new layout on demand.
Both board models and partial-fence failure tests. Next requalify
mapping state after reset/extension transitions with pages closed, then
solve full-capacity scratch protection/mediation. No new native test.

# Current v0264 checkpoint

Read `handoff/HANDOFF-v0264.md` and `docs/v0264-packed-owner-map.md`.
Real 1MiB ET4000AX PACKBANK v0263 PASS in all 16 banks; native log
preserved. Qualified nonzero packed byte location and owner coverage
implemented in hardware backend only. No packed latch route inferred.
Next prioritize shared BIOS/extension transition and full-capacity DOS
scratch protection/mediation. No repeat native test for this overlay.

# Current v0263 checkpoint

Read `handoff/HANDOFF-v0263.md` and `docs/v0263-packed-bank-test.md`.
The bounded PACKBANK DOS diagnostic is prepared; real 1MiB ET4000AX
mode-2E read/write bank evidence is pending. No production mapping
changed. On physical PASS, extend only the hardware backend with
qualified packed bank mapping. Then solve ordinary mode transitions
and full-capacity DOS scratch provenance. v0262 OS boundary stays.

# Current v0262 checkpoint

Read `handoff/HANDOFF-v0262.md` and `docs/v0262-owner-map-boundary.md`
first. Windows resident context now binds a chipset-neutral VGA-family
owner map; ordinary observation and coverage live in common VGA, and
ET4000 state/bank decoding in its own backend. Regression guard compiles
and relocatable-links the base VDD without any chipset dependencies.
The same physical qualification limits apply. Next qualify packed bank
mapping with a short sparse test, then handle mode transitions and
full-capacity DOS guests. No installable independent VDD yet.

# Current v0261 checkpoint

Read `handoff/HANDOFF-v0261.md` and `docs/v0261-scratch-coverage.md`
first. Real ET4000AX v0260 CR22 0/16; oracle+VRAM 16/16. Resident CR22
path retired. Track union of reachable rows on all observed direct
page/bank epochs, select unchanged scratch from last private store.
Next qualify nonzero packed banks with a FAST sparse physical test,
then address actual system mode changes and all-capacity DOS guests.
No production VDD or native install.

# Current v0260 checkpoint

Read `handoff/HANDOFF-v0260.md` and `docs/v0260-latch-read.md` first.
Qualified direct CR22 latch capture may eliminate scratch reservation.
Currently disabled for all real hardware. Request focused DOS LATCHREG
evidence before qualification; if unavailable, return to exact scratch
reachability/reservation and DOS foreground handling. No production VDD.

# Current v0259 checkpoint

Read `handoff/HANDOFF-v0259.md` and `docs/v0259-owner-ports.md` first.
Physical owner scalar port routing now tracks real AC/DAC events.
Direct native page access invalidates latch scratch evidence: next tackle
a real system scratch reservation and foreground DOS latch policy before
claiming native ownership switching. Then selected lifecycle/public services.

# Current v0258 checkpoint

Read `handoff/HANDOFF-v0258.md` and `docs/v0258-resident-context.md` first.
The old private-selector/render interval source has been retired.
The conventional resident owner backend now connects shared capture/restore.
Next: real owner port routing and hidden-state handling, lifecycle/public services.

# Current direction (v0257)

Read `handoff/HANDOFF-v0257.md` and `docs/v0257-native-vdd-route.md` first.
The standard VDD owner/page-fault route and stable **resident-only** ring-0
physical mapping supersede the v0255/v0256 experimental private client
selector/render interval plan. The remainder below is historical baseline
context, not a requirement to pursue that experiment. Maintain the same
portable renderer, donor-free resources, and small chipset backend goals.

# Next phase — v0255 checkpoint to independent native VDD

## What is complete, and what is not

This full handoff is deliberately at a boundary before real native
access integration. No C, assembly, asset, test or build-script
changes since v0255. The staged policy is internally integrated and
passes the host suite; avoid assuming that means actual Win386
hardware access or a linkable production VDD has been demonstrated.

* Original resource generator (v0200/01): donor-free complete build
  by default. S3 Enhanced software original-resource smoke accepted,
  not exhaustive. Both donor-free targets subsequently built with
  Watcom; explicit full ET4000 native original-resource runtime
  confirmation is not recorded. Keep donor comparison as a local
  optional audit; never distribute Microsoft VGA.DRV or OEM binaries.
* Common VGA/ET4000AX state, memory, plane, latch, AC/DAC, timing,
  private virtual guest ports and banked backing: substantial shared
  implementation and targeted native DOS qualification. Only tested
  board/profile/route cases qualified; no automatic detection or
  universal hidden-state claims. S3 acceleration remains deferred.
* Native Win386 *isolated* diagnostics accepted: descriptor loader,
  lifecycle/query, real VM registry, fixed page allocation/backing,
  isolated port IN and isolated V86 mapping/revoke (v0232/35/37/38/45/46).
  None acquired live VGA ownership, hooked OEM VGA, granted actual
  protected-mode VGA access or proved a complete VDD. No repeat
  requested. Read HISTORY-v0255.txt for evidence paths and specifics.
* v0247–55: staged real resource registration shims, DDB/control/fault
  boundaries, scheduler observations, V86 fence/readback, deferred
  owner selection, private LDT and physical mapping, integrated
  whole-operation PM producer protocol. Host/mocked VMM tests only
  for the replacement path. Actual selected VDD context, public
  router, board decode/ownership, scheduler/IRQ/nested execution
  proof, physical port/page/fault completion, real driver DDI
  integration and public VDD services/grabber still unresolved.
  Reserved VDD device ID 000Ah and 14 service relocations staged;
  init order candidate needs qualification. No production link recipe.

## Read in this order

1. `handoff/HANDOFF-v0255.md`, `docs/v0255-vdd-render-interval.md`.
2. `docs/v0254-vdd-physical-grant.md`, `docs/v0253-vdd-aperture.md`,
   `docs/v0250-vdd-fence.md`, `docs/v0252-vdd-transition.md`.
3. `docs/v0249-vdd-entry.md`, `docs/v0248-native-resource-bindings.md`,
   `docs/v0247-vdd-resources.md`, `docs/v0243-system-bootstrap.md`,
   `docs/v0244-initial-dos-text.md`.
4. `handoff/HISTORY-v0255.txt`, and earlier handoffs/evidence only
   when relevant. README is a chronological record: old roadmap
   paragraphs, including older pending-test language and v0198
   link, are not the present state. v0255 and this handoff supersede.
   Original START/NEXT from v0198 preserved with -v0198 suffix.

## Critical invariants and main next work

**Architecture:** portable C89 owner/registry/map/producer/transition
are OS-neutral. Win386 specifics belong under windows/win31/vxd and
Win16 adapter; board decode and actual access belong in the small
existing VGA/ET4000 hardware layers. Do not duplicate renderer or
create chipset-dependent VDD protocol. WfW 3.11, Windows 95/98 remain
objectives, not implemented OS adapters yet.

**Ownership:** no hardware grant by logical owner alone. Every VM
has private backing, exact generation, independent presentation state.
Initial system bootstrap only under real exclusive hardware authority
from first authorized startup capture (v0243); separate independent
firmware text seed (v0244), do not clone desktop into DOS guests.
Physical V86 fullscreen guest grant, actual mode/route policy and
windowed DOS presentation still missing. Do not capture/replay against
an existing OEM VDD, claim unsupported device ports, or use guessed
register/latch data.

**Operation interval:** inspect
`windows/win31/vxd/pal_vdd_interval.[ch]`, `pal_vdd_pm.[ch]`,
`pal_vdd_aperture.[ch]`, `pal_vdd_fence.[ch]`, `pal_vdd_switch.[ch]`,
`palvap.asm`, `palvfence.asm`, `palvpm.asm`,
`windows/win31/pal_pm_{protocol.h,client.[ch],native.c}`,
`palpm16.asm`, `common/rg_video_{map,producer,transition}.c`,
`tests/test_video_registers.c`.
IDLE has producer drained and private aperture fenced, even system
logical owner. ENTER after actual authority and all-VM closed PTE
audit: map only physical A0..AF in actual current system VM;
readback all VM aliases/descriptor; then token and private selector.
PM protocol v2 returns CX selector only on successful ENTER, SI:DI
token; all other replies CX version. HELLO no grant. Client validates
selector shape only and makes it accessible only while ACTIVE.
LEAVE after real complete proof drains, retires exact token, closes
descriptor then all V86 A0..BF mappings and verifies; only then
deferred event may switch. No auto admission on logical system
selection. No blind retry, lost reply may leave actual raw grant
active; retain quarantine. Nonvetoable lifecycle events not queued
as optional focus changes.

**Immediate v0256 direction:** decide and qualify the actual native
protected-mode access and physical port/page/fault route. Validate
effective PM privileges and selector limit/type/access in Win16
context; native memory access qualification distinct from copied PTEs.
The candidate private selector is to system VM CB_High_Linear+A0000,
not a new arbitrary alias. Could be supervisor-only/unusable in PM,
or expose shared system V86 memory through other descriptors; not a
security boundary. Need fresh high/low exact physical A0..AF PTE
readback, native effective PDE/TLB behavior, real serialized
resident scope and actual producer provenance, mode ownership,
nested BIOS/V86/IRQ/other PM alias/port exclusion, and no new-VM
inheritance of a live mapping. Do not edit KERNEL __A000H or use
_MapPhysToLinear session-lifetime permanent mapping; do not suppose
descriptor nonpresent revokes cached segment state. No hardcoded
ring assumptions. If candidate fails, reassess documented revocable
route including safe trapped/mediated access. Design concrete evidence,
not another layer of affirmative proof mocks.

Then connect actual physical port/page handler, hidden-state/accounting
and startup/shutdown/control router, incorporate interval into real
Win16 DDI boundaries with explicit client completion. Physical scalar
I/O bridge currently only handles virtual guests; real physical route
pending. No per-pixel map/grant; batch whole synchronous operation.
Optimize overhead after correctness; do not leave raw access open
outside qualified interval. Host architecture and actual native proof
are separate. First isolated meaningful integrated native test only
when actual VDD/PM path is safe to run on disposable VM; preserve
working driver and VDD/grabber for comparison and rollback.

**Public VDD/grabber**: implement needed public service and lifecycle/
message mode contracts before claiming complete VDD. Qualify actual
device initialization order and exact VMM callback disposition.
No dummy success service or invented undocumented DDB walk.
Prior guide references are in docs/v0201, v0247–55. First independent
desktop/fullscreen DOS/text/Alt+Enter and repeated state restore,
then windowed DOS/grabber. Standard-mode GR2 separate; Enhanced
mode routine target. Do not presume VDD alone handles all DOS support.
Eventually build/install simplified Windows Setup/INF-equivalent
configuration with rollback and supported modes. Keep original
resource pipeline, no VESA dependencies.

## Build commands and testing cadence

Maintainer Ubuntu/Open Watcom v2 host at ~/dev/palettium,
86Box DOS 6.22 + Win3.1, ET4000AX (256/512/1024 KiB) and IBM VGA
reference, S3 Trio64 for software baseline. No Watcom/86Box installed
in the agent host. Current known last combined native master
v0241 = 133/134, sole DLL link repaired v0242 and user confirmed
isolated build works (not fresh combined 134/134). v0255 actual
host suite 360 PASS lines, 169 planned jobs, mock native master
success plus GCC freestanding 32-bit syntax (not Watcom).
No native Windows test solely for this package; no new PAL*.386
experimental device line required. Keep prior normal VDD, display
driver and grabber; stop experimental lines after qualification,
do not delete legitimate OEM components. Snapshot before runtime
changes. Verify newly built file copied to VM before analyzing
stale logs/version differences.

    make test-all
    make native-list
    make native-all   # user's Watcom host only; native compilation, NOT VM test
    make check-all    # sequential host + native, if desired

Native build log: build/native-check/NATIVE.LOG, root recipes
canonical, old make -f makefiles/Makefile ... works.
    sh tools/build-palwin31-complete.sh ET4K
    sh tools/build-palwin31-complete.sh S3T64
These remain OEM-compatible production candidates and do not install
a replacement VDD. Use S3Accel=0 in Enhanced. Driver 8.3 names
PET4K31.DRV / PS3T6431.DRV (future PET4K311 for WfW);
C:\PALLOG.TXT. KERNEL-only early imports, 8 KiB segment reserve.
Actual performance backlog: Paint drag still lags VGA, large brush/
line scroll slower, acceleration later once independent ownership
works; bare-metal speed not measured in emulator. Do not resume
v0198 S3 OEM acceleration troubleshooting.

## Packaging

A clean source-only copy of this snapshot passed `make test-all`
(360 PASS lines); see `handoff/evidence/v0255-clean-snapshot-test-all.log`.
Native-list exactly matches the 169 planned jobs.

Snapshot is complete v0255 source after all overlays, no Git history,
no binaries, no generated tests/exes or build outputs, no donor
driver/grabber/Windows resources; historical evidence includes
text logs/maps and visual test screenshots. Maintain fixed-width
versions, incremental small palNNN.zip and .tar.gz, UTC ZIP
timestamps, per-overlay checksum and handoff. Historical checksum
files verify original revisions; current full package manifest
verifies current snapshot. Do not reapply prior overlays.
