# v0285 — separate VMM entry image from DOS text seed

## Native observation and documented contract

v0284 user's real ET4000AX startup trace:
**47:12 ggggggGG-rrrrrrRr**. The stage 47h is the observed BDA
video mode; detail 12h is the VGA 640x480 planar graphics mode.
Green 03h = Sys_VM_Init; red 02h = terminal refusal. This time
Device_Init and Init_Complete have passed, including the earlier
cursor-hiding service. The mode-03h requirement in
pal_vdd_system.c directly caused the recorded refusal. The BDA
alias and double-read checks ran successfully to get to stage 47h.
Physical fencing, complete capture and ownership publication
remain unqualified on the native host.

Matt Pietrek, Windows Internals (1993), chapter 1, explains that
WIN.COM's VGALOGO.LGO changes the video mode and renders the
logo before WIN.COM spawns WIN386.EXE:
https://www.bitsavers.org/pdf/microsoft/windows_3.1/Pietrek_-_Windows_Internals_1993.pdf
The Microsoft Windows 3.0 DDK Virtual Device Adaptation Guide,
chapter 18, specifies initialization of system VM state at
Sys_VM_Init and correct display state on returning to DOS:
https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/

The state at protected-mode entry is not necessarily the state
before WIN.COM. The DOS text seed and the VMM entry snapshot
are distinct concepts. The earlier claim that the initial image
was necessarily original firmware mode-03h cannot hold in the
normal splash-screen boot path.

## Mode-independent system capture and reversible handback

The shared BDA representation is now PAL_VgaBiosData, an opaque
pair of video-specific byte slices. PAL_VgaTextBios remains a
compatible typedef for the separately qualified text seed API.
Only the text-seed algorithm may interpret the slices as a
mode-03h startup candidate. No text seed is created for this
system-only native lab; DOS VM creation is still vetoed.

For the actual registered system VM, read the exact video BDA
slices with the existing low/high same-PFN witness, current
VM/roster checks, and stable double-read. Remove the mode03,
80-column, 25-row *interpretation* from that opaque snapshot.
No BIOS mode table, new chipset dependency, guessed text state,
or hardware state derived from BDA metadata. The independent
physical authorization, full fence, normalized register/access/
latch snapshot, full VRAM copy and verification, board-specific
extension check, normal restore and route publication remain
mandatory. Entry BDA is re-read and compared during initial arm
before publication, detecting changed data across capture/replay.
Once booted, normal desktop BDA updates do not invalidate the
immutable entry image.

Rename internal single-system restore_firmware/firmware_restored
to restore_entry/entry_restored to describe what is actually
captured. On System_Exit, fence and restore the untouched entry
image and exact BDA slices, preserve outside bytes and release
the system lease as before. Do not fabricate a text mode or
assert these bytes are the pre-WIN DOS state. The earlier native
failure returned to a text prompt even though the VDD did not
touch hardware after the logo, but this does not prove clean
normal DOS return after a booted lifecycle. The DDK requires
correct DOS handback; qualify that separately on the real host.
A mode12 capture is **not** a validated DOS-return sample or
the basis for fresh guest fonts/BIOS state.

## Trace detail

Trace-only diagnostics now sharpen the next boundary without
new separate probes. See v0283/v0284 docs for prior stages.

- 47:xx = observed entry mode (informational now, no mode veto).
  The old 48/49 mode-shape checks are removed.
- 42:xx = fence attempt/failure; xx=00 entering, otherwise
  PAL_VddFenceResult (01 defer, 02 scope, 03 roster, 04 modify,
  05 readback; input 00). 4A:xx gives a failing PTE page if
  available, or an arm audit result if no page was reported.
- 43:01/02/03 = initial bus begin, physical capture, bus end.
- 4B:01/02/03 = restore bus begin, physical restore, bus end.
- 44:01/02/03/04 = owner/map arm precheck, pre-route audit,
  platform routes/session refresh, post-route audit.
- 4C:00 = entry BDA witness/data changed across capture/replay.
Arm failure freezes before any best-effort refence can overwrite
its diagnostic. Normal builds have no trace I/O.

## Regression

Selected native platform tests for VGA and ET4000AX, each with
text and mode-12h graphic entry state. Test-only register
fixtures; no production mode table. Verify real selected
bootstrap, exact retained BDA, full VRAM, actual A000/B800 owner
page and native port operation, live register and BDA mutation,
unchanged original snapshot, normal restore of registers/VRAM/
BDA, neighboring-byte preservation, guest veto and exact
release. Old text tests and new splash cases run in separate
processes so one-shot resident board binding is not weakened.
PTE mismatch, divergent low/high BDA bytes, and changed BDA
during a physical capture/replay refuse map publication.
Independent actual text-seed tests retain strict mode-03h
and glyph/layout validation. GNU 32-bit graphs and packer tests
run separately; actual Watcom runtime test pending.

## Next actual test

Apply over v0284. Build and pack same system-only traced lab
as before; replace freshly packed PALVDBG.386 in the disposable
VM, stock VGA display and grabber, same ET4000AX 1MiB board and
sole [386Enh] display=PALVDBG.386. Cold boot, WIN /3 /B.
Do not disable the logo to hide the underlying bug. If desktop
starts, do not launch DOS applications; test normal Windows
exit once and note whether the DOS prompt is readable. If
Windows quits/hangs, record full ISABugger status bar before
reset. Restore snapshot if needed. No D000 reservation.
