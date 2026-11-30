# Palettium v0097 — dual-mode baseline and handoff

## Goal and constraints

Build a reusable C89 graphics driver framework for Windows 3.1, WfW 3.11,
Windows 95 and Windows 98. Share software rasterization; small hardware
backends provide modes, banking, palette and optional per-operation
acceleration. ET4000AX first, ET4000/W32 or S3 later; no VESA dependency.
Work one runtime defect at a time. Preserve both Standard and Enhanced.
Linux/Open Watcom v2, 86Box MS-DOS 6.22 + Windows 3.1. Repository
`~/dev/palettium`; sequential fixed-width vNNNN tags, small overlay patches,
SHA-256 checksums, UTC extended ZIP timestamps. README reflects current
state, not cumulative milestone history. Apache-2.0, NOTICE retained.

## Validated baseline

v0096 PALWIN31.DRV, 512 KiB ET4000AX, 640x480x256 (BIOS 2Eh), OEM
VDDTLI4.386, V7VGA.3GR, VGACOLRX.GR2 and local VGA startup resources.
User-tested in both Windows modes. Evidence (original logs in
`docs/runtime/v0096/`):

* Enhanced startup-only mode: 20261130-000740, Calculator and Clock
  minimize/maximize/restore successful, 626 moves, 1133 checks, no cursor
  mismatch, normal shutdown. The same operations hung on v0095 runtime 0.
* Enhanced full runtime: 20261130-001953, both apps passed, BG=FG=recovered
  FG=repaint calls=returns=3; permissions 151/151, no deferrals, cursor
  moves 1371, checks 2347, scan batches 294, blits 4460. Hook removal and
  BIOS mode restoration successful. One nonfatal TEXT FAIL REASON=0004.
* Standard: 20261130-003019, legacy mailbox selected, three successful
  Enable0/Disable cycles, zero cursor mask mismatches/rejects and BIOS
  restore returns. User reports good runtime. DOS full-screen only; no
  Alt+Enter window toggle expected (Microsoft KB Q83988).
* Failing v0095 startup-only log 20261130-000047 confirms neither INT 2Fh
  hook nor native USER repaint is necessary for the hang. v0090 fixed
  empty text clip intersections but did not fix hang. v0091 logging masked
  it; v0092 timer disabled was unusable; v0093 batching disabled still hung;
  v0094 atomic compositor ownership/stack readback hardening was insufficient.
  v0096 replaces legacy CLI/IRET coordinate mailbox with single 32-bit
  publish/sample in Enhanced only. Strong runtime evidence, not proof of
  the exact mechanism of the former freeze. Standard retains legacy path.

v0097 changes only missing-key defaults in the unified profile: mailbox386
on in Enhanced, RenderTrace off in both. Existing explicit overrides remain
available. Native v0097 still needs a short regression with the optional
keys absent. All previous authorization gates and renderer code remain.

## Configuration and build

Preserve existing sections and other settings. Working reference:

```ini
[boot]
display.drv=PALWIN31.DRV
286grabber=VGACOLRX.GR2
386grabber=V7VGA.3GR
[386Enh]
display=VDDTLI4.386
[Palettium]
VRAMKiB=512
TrialEnable=4401
EnhancedStartup=4402
EnhancedHook=4403
EnhancedRepaint=4404
```

Optional v0097 defaults: RenderTrace=0, HangTrace=0, CursorTimer=1,
CursorScanBatch=1, EnhancedRuntime=2, CursorMailbox386=1 (Enhanced only).
Retain switches for future diagnosis; remove them from normal INI to test
defaults. EnhancedRuntime 0 disables hook and native repaint, 1 observer
only; avoid DOS switching in those diagnostic configurations. Timer=0
makes mouse lag badly; do not use for ordinary testing.

```sh
make -f makefiles/Makefile clean
make -f makefiles/Makefile test-all
sh windows/win31/build-palwin31.sh
python3 tools/win31_trial_resources.py ~/Downloads/vga.drv --extract tests/exes/PALBOOT.res
wrc -q -bt=windows tests/exes/PALBOOT.res tests/exes/PALWIN31.DRV
python3 tools/win31_trial_resources.py ~/Downloads/vga.drv --verify tests/exes/PALWIN31.DRV
python3 tools/check_win31_imports.py tests/exes/PALWIN31.DRV
python3 tools/check_win31_resident.py tests/exes/PALWIN31.DRV
```

Native build requires Watcom (not installed in assistant's container).
Host tests model behavior, not actual Win16 ABI/interrupt/VDD execution.
Copy newly resource-bound binary into VM SYSTEM, verify startup markers,
run WIN /S and WIN /B (confirm mode). Use disposable VM snapshots. Save
C:\PALBOOT.TXT after each run. Do not redistribute donor resources or OEM
binaries. Keep v0096 binary and VM snapshot for rollback.

## Next work

After v0097 smoke test with default keys absent, investigate Paint's black
canvas and rectangle hang separately. First establish reproduction in each
mode and distinguish display surface from memory bitmap. Inspect Win16 DDI
contracts, especially device-dependent bitmap/DeviceBitmapBits handling,
BitBlt/Output, memory bitmap limits and GDI fallback behavior. Current
single-segment 1/8bpp memory adapter has a 64 KiB constraint; possible large
bitmap issue, not an established cause. Use bounded diagnostics or host
regression when possible, avoid interrupt-time DOS/file I/O. Do not regress
Calculator/Clock, responsiveness or switching. Track nonfatal text failure
0004 independently. Full VDD assisted save/restore, arbitrary mid-draw
switching, broader capacities/OSs, independent grabber/VDD and installation
remain unvalidated. Alt+Tab is intercepted by GNOME; user does not want
host keybinding changes; Alt+Enter suffices for tested Enhanced transitions.

Start fresh chat with the full source checkpoint and this document; ask
assistant to read current README, this handoff, relevant source/tests and
v0096 notes before changes. Continue from v0097, not older summaries.
