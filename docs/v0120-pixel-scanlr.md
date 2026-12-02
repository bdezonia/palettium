# v0120 — Physical Pixel and ScanLR on all validated operands

## Status and scope

Apply over the stable v0119 source tree. v0119 passed the user's Enhanced
smoke test; this patch is host-validated, pending Watcom and 86Box validation.
Paintbrush spray-can white on black was reported not working at v0112. Its
cause is not established. Two definite DDI compatibility omissions are fixed:
Pixel and ScanLR previously refused all DDB operands. No application-specific
logic, native mode extension, color-model reinterpretation, or mailbox change.

## Contract and implementation

Microsoft Windows 3.0 DDK Device Driver Adaptation Guide, chapter 10, Pixel:
https://www.pcjs.org/documents/books/mspl13/win/w3ddkadp/ . Windows 3.1 DDK
ScanLR help: https://dos-help.soulsphere.org/ddag31qh.hlp/ScanLR.html . Both
accept device and memory bitmap targets. Pixel reads return the physical color;
non-null DRAWMODE writes use its ROP2 and return 1, failure 80000000h. ScanLR
includes the starting pixel; style bit 0 selects equal rather than unequal,
bit 1 selects left rather than right. Returns x coordinate, FFFFh on a completed
miss, 8000h on invalid request. No application clip rectangle is supplied; enforce
surface bounds. Native physical monochrome values are 0/1, color indices 0..255.
Reads ignore the color argument. Reject invalid ROP/style, unrepresentable
write/scan color and out-of-range coordinates before storage access.

`rg_pixel_valid` exposes the existing coordinate/storage validation without
reading. `rg_gdi_pixel` and `rg_gdi_scanlr` operate on initialized devices using
selected pixel operations, storage masks and full-width ROP2; success status is
separate from the raw result. The copy path uses RG_Ops.pixel without reading the
old raw pixel (packed storage may still read its containing byte). Shared scan
uses scalar access for now; format-specific span optimization is a future step.
The old screen bridge delegates to the same shared code after its existing
screen checks. Native Pixel/ScanLR bind screen or memory through the same
`pal_win16_device` helper as BitBlt/Output; reuse validated ordinary/huge DDB
transport. No flat FAR cast or new allocation. Screen calls hold the cursor and
exclude one pixel or the reachable row interval, then release; memory calls do
not enter the screen guard. Existing mode/VDD gates and cursor protocols remain.

## Bounded diagnostics

`[Palettium] PixelTrace=1` enables samples only, default off. Independent from
RenderTrace/DrawColorTrace and their startup budgets. Each operation/target
combination logs its first 32 successes and first 8 failures (720 total maximum).
Sample lines `POINT READ`, `POINT WRITE`, `POINT SCAN` contain nine hex WORDs:

    target x y color_lo color_hi rop_or_style result_lo result_hi success

Read mode zero; invalid DRAWMODE can report FFFF; invalid/unbound targets may
report zero mode. Coordinates are signed 16-bit. Targets: 0 invalid/unbound,
1 screen, 2 small mono, 3 small color, 4 huge mono, 5 huge color. Shutdown
records `POINT OP` (0 read, 1 write, 2 scan), `POINT TARGET`, `POINT CALLS`,
`POINT FAILURES` contain saturating counts whether or not samples enabled;
ScanLR completed misses are successes. Existing PERF PIXEL is retained.
These are session totals and first samples, not application identification or
elapsed times. Startup may consume samples; totals still count later calls.
Do not infer absence of a particular operation from a missing sample. File
traces are task-context only and may perturb speed; do not use trace-on timings
as performance benchmarks.

## Validation

- Original package and v0119 SHA-256 manifests verified before editing.
- 1,280 new shared Pixel ROP2 cases (ten formats, 16 operations, four source/
  destination combinations, flat and callback storage); independent byte-layout
  and bitwise oracle, all four scan styles, misses, bounds, invalid input,
  no unwanted writes, hardware dispatch and no byte reads on aligned copy.
- Actual Win16 source compiled in host FAR stubs with and without BOOTTRACE:
  small and huge 1/8bpp DDB point writes/reads and scans, segment boundary/padding,
  packed neighbors, invalid targets and arguments, cursor exclusion and balance,
  bounded samples/failures. Corrected older screen-write test expectations: the
  former test mock returned the written color, unlike the actual DDI's return 1.
- Existing screen bridge, ET4000 bank-boundary, mode-gate and all other host
  tests pass. Clean was run; first complete attempt found the profile mock
  treated unknown PixelTrace as Enhanced-only. Updated mock to explicitly
  handle this common setting and test default/override. Full test-all rerun
  exited zero (123 PASS messages, some already-built executables reused).
- Shared point/ROP test passed AddressSanitizer + UndefinedBehaviorSanitizer.
- No native Watcom executable/link audit or 86Box runtime here. Host FAR stubs
  cannot validate actual selectors, ABI, VDD behavior or the reported spray defect.

## One Enhanced-mode validation run

From repo root:

    unzip -o -DD ~/Downloads/pal120.zip
    sha256sum -c checksums/CHECKSUMS-v0120.sha256
    make -f makefiles/Makefile test-all
    sh tools/build-palwin31-complete.sh ~/Downloads/vga.drv

Copy freshly built `tests/exes/PALWIN31.DRV` to the VM's
`C:\WINDOWS\SYSTEM\PALWIN31.DRV`; retain v0119 and VM snapshot. Merge
`PixelTrace=1` in existing `[Palettium]` keys, leave RenderTrace/HangTrace off,
CursorTimer and CursorScanBatch on; do not change other validated startup keys.
Start Enhanced with `WIN /B`. In Paintbrush use a 320x240 color canvas:
fill black, spray white, then try a bright color and confirm whether dots appear;
try pencil and a small bounded flood-fill for comparison. Note any cursor
flicker or hang. Close Paintbrush and Windows normally, preserve C:\PALBOOT.TXT
and report visible outcomes. Set PixelTrace=0 afterward. No Standard repeat
needed for this routine change. Restore snapshot if a hang occurs; retain log.

## Follow-up

If spray still fails, correlate point target, ROP and physical color samples,
counts and existing draw traces before expanding instrumentation. If it works,
confirm the result and proceed to the remaining text diagnostic and native
profiling. Windows 3.1 DDK ExtTextOut help
(https://dos-help.soulsphere.org/ddag31qh.hlp/ExtTextOut.html) specifies zero
count fills only with ETO_OPAQUE and a no-output/error sentinel otherwise;
reason 0004 may be a correct no-output return rather than a rendering bug.
Retain current behavior until dedicated contract tests; do not simply remove
trace or report a text fix. ScanLR now supplies workload counts for later
flood-fill investigation, but speed improvements need trace-off native evidence.
