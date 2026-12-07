# v0183–v0185 — optional S3 2D engine in Windows 3.1

## Recorded v0182 native result

Original Trio64 4 MiB Standard mode successful startup: build marker
v0182 S3 TRIO64, Enable(1) and Enable(0) OK, flags 0419h, exact
identity/capacity, BIOS saved 12h, native 69h verified, host attached,
palette initialized, PDEVICE published. Shutdown records 63
accepted cursors, zero rejects/mask mismatches, 2785 scanlines,
1432 BitBlts, 1562 Pixel calls and zero point failures; BIOS 12h
restore returned. Actual user log at handoff/evidence/v0182-PALLOG.TXT.
The log establishes startup/drawing/shutdown, not visual or speed
comparisons. Native DOS v0179 ACCEL had already passed all 99
comparisons; engine wasn't used during v0182 Windows.

## Changes

- v0183: S3 native Win16 word-port callbacks and opt-in S3Accel=1
  profile. Start existing DOS-validated engine before publishing
  the PDEVICE; don't alter GDIINFO or existing Standard-only gate.
- v0184: small reversible engine check in the real Windows startup
  path. Save 8x2 pixels crossing 64 KiB boundary at logical offset
  65534, seed reference, shared GDI solid PATCOPY, same-screen
  overlapping SRCCOPY and SRCINVERT (XOR), compare against software,
  restore and verify saved pixels. Require one native command fill,
  two native blits, no fallback, and no fault. On failure roll back
  host/BIOS state; on success clear smoke command counts so final
  statistics describe workload only.
- v0185: immediate first-timeout diagnostic (stage, status, whether
  command submitted), plus full 32-bit workload counters on Disable.
  No unsafe timeout replay; the engine quarantines the aperture and
  the shutdown path restores the video mode. No separate rendering
  implementation or change to ET4000 behavior.

Existing RG_Ops.fill and RG_Ops.blit are the dispatch points. Normal
GDI solid rectangular/scanline COPY and eligible same-screen binary
ROP operations reach S3 via common code. Clipped, mixed-format,
patterned, memory-related and other unaccelerated operations retain
the established software paths; some fallback counters only count
operations routed through an S3 override (not all software work).
Text, cursor, line and pixel remain software. No MMIO, VESA or new
capability mask. Engine operations are synchronous, and the existing
GDI cursor hold/exclusion protects task-side engine operations from
timer composition. No Enhanced or switching permission yet.

If S3 engine wait times out, no further aperture access or blind
replay; log fault immediately. Runtime drawing can stop, so use
disposable VM/recovery; this is not a general-purpose releasable
driver. The existing void RG_Ops callbacks do not report errors
to GDI; failure is quarantined rather than retried.

## Native test (same working S3 Windows VM)

Apply patch over v0182. Rebuild:

    sh tools/build-palwin31-complete.sh ~/Downloads/vga.drv S3T64

Copy new tests/exes/PS3T6431.DRV to C:\WINDOWS\SYSTEM; preserve
backup of old driver and SYSTEM.INI or snapshot. Keep existing
[Palettium] VRAMKiB=4096 and S3TrialEnable=7641. Add:

    S3Accel=1

Use WIN /S (still Standard mode). No new settings or ET4000 retest.
Expect S3 ENGINE INIT OK, S3 ENGINE SMOKE OK and ENABLE0 OK.
Test window movement, Paintbrush colored strokes (thin/wide brush),
solid fills and selection/drag, text and cursor; close Windows
normally. Send C:\PALLOG.TXT on exit or failure. Expected stage 4,
fault=0, submitted=0, nonzero fill and blit counters. Counts are
logged as HI/LO hex words. No map upload needed unless audit fails.

To recover if acceleration fails, reboot to DOS and set S3Accel=0
or remove it (default off), or restore v0182 snapshot. Native engine
performance is not established by host models or DOS results.
After this Standard-only functional test, do not repeat Standard
for ordinary rendering regression. Next establish a separate S3
Enhanced VDD/grabber contract. Never use ET4000 VDD as S3 surrogate.

## Host validation

Full test-all 227 PASS reports; S3 host ASan/UBSan pass with LSan
disabled. Opt-in invalid value/missing word-port refusal before mode,
init timeout, command timeout, wrong engine pixels and rollback,
restored startup pixels and zeroed workload counters, actual shared
GDI rectangles/scanlines/BitBlt and software cross-surface/clipped
fallback tested. Existing native source-selection host link passes
with S3 engine, no unresolved Palettium symbols. Watcom and actual
Windows engine execution pending.
