# Palettium — v0143 checkpoint

Read this note, VALIDATION.md, HANDOFF-v0133.md (detailed architecture,
historical runtime, conventions and backlogs), README, docs/v0136 through
v0143, and docs/v0119-format-audit.md before continuing. Earlier historical
pending-test statements may be superseded by this file or VALIDATION.md.

## Mission and constraints

Portable C89 graphics-driver framework for Windows 3.1, WfW 3.11,
Windows 95/98; shared software rendering and per-operation hardware
overrides, small chipset-specific hardware backends and OS-local
Win16 segmentation. Avoid VESA. Do not turn into an ET4000-only driver.
User builds Open Watcom v2 in Ubuntu and tests 86Box; local tests here
are host/simulated, not native builds. Only routine Enhanced Windows
tests, no Standard repeats unless genuinely mode-specific. Ask user
first if stale marker/duplicate log suggests wrong file copied. Small
sequential fixed-width patches, update marker/docs, fresh ZIP and
tar.gz, SHA checksums, run full host suite and verify archives. Never
distribute proprietary binaries, ROMs or donor VDD/grabbers. Preserve
working paths. Keep context manageable.

## Native status

- v0133 native Enhanced ET4000AX 640x480x256 stable, Paintbrush
  selection usable, residual drag lag. v0136 adds opt-in 800x600x256
  (BIOS 30h, reference 512 KiB card and OEM VDD/grabber); user desktop
  and switch logs pass. v0136 latest native Windows baseline, primary
  64127/65536 bytes, only **1409 free**, secondary 9093, DGROUP 24604,
  KERNEL-only. Native 640-wide default preserved. Native code since
  v0136 unchanged except build markers; do not assume later native
  driver builds/runtime. See v0136 docs and evidence.
- Shared ten formats and converted operations host-tested since
  v0119. Native PDEVICE, renderer binding, DDB 1/8bpp, ColorInfo,
  object and palette paths still INDEX8-specific. WfW/95/98 not yet
  working adapters, no native direct color or planar Windows mode.
- v0137 DOS BIOS 12h native pass all raw and logical bytes and 256
  tile samples; slow due repeated scalar plane operations.
- v0138 staged GDIINFO and generic fixed16 model, never advertise yet.
- v0139 staged small/huge planar memory DDB provider. Initial small
  plane-sequential hypothesis superseded by v0141; do not revive it
  on the strength of old docs.
- v0140 PALVGA native Microsoft VGA.DRV public GDI reference on
  Enhanced, 16 exact nearest RGB, 513 pixel reads, five 48-byte
  dumps, 19x3 and huge 640x480 crops. v0141 replay proves consistent
  public row-interleaved layout and nibble palette, old hypothesis
  mismatches 274 of 285 pixels. Private DDI BITMAP/huge selector
  layout not yet observed, public GetBitmapBits may transform bytes.
  PCOLOR candidate driver-defined zero-extended nibble; DRAWMODE
  physical pair tests, not yet live. Raw index 7 dark gray, 8 light gray;
  reference table now shared in common/rg_fixed16.c.
- v0142 PALPLAN 512 PALETTE native 86Box DOS pass, all programmed
  AC/DAC values and 16 BIOS centers, screenshot sampled exact
  DAC-expanded values, mode restored. First log stale v0137, correct
  evidence saved. Generic vga_palette module, no native Win16 link.
- v0143 generic mode-12 RG_Hardware backend host-staged, not linked
  native, lifecycle preflight/rollback/open/close/reopen coverage.
  640x480 logical INDEX4 pitch320, capacity153600; physical four
  planes pitch80, no bank extension. Fixed palette, no dynamic
  palette hook, no acceleration. See docs/v0143-planar-hardware.md.

## Next concrete steps

1. Extend Win16 PDEVICE/host admission and GDI publication to staged
   format-aware candidate, isolated from INDEX8 native route. Model
   raw 4bpp screen and separate 1x4 memory DDB dispatch; use fixed
   table and nibble PCOLOR consistently for DRAWMODE/pen/brush/mono
   conversions, pattern/DIB/text/cursor. Audit native code size
   before linking (split Win16-local cold gateways, not shared code
   segment hacks), maintain existing PDEVICE ABI and KERNEL-only
   imports. No claim of support before integrated tests.
2. Win16 platform mode/ownership and VGA VDD/grabber lifecycle,
   explicit experimental opt-in 640x480x16, transactional startup
   and rollback. GDI style-1 advertises only actually implemented
   route; native style-0 cannot enable merely because DOS passed.
   Enhanced startup, draw, save/restore, DOS switches, clean exit.
   Instrument actual private DDI layout and compare to candidate.
3. Investigate a verified actual DAC/ROM for high color (not VESA).
   Do not get stuck indefinitely on ET4000 or 16/256-color
   optimization. Bring S3 Trio64 candidate as genuinely different
   chipset family with DOS mode/palette/aperture validation and
   software baseline, then native integration and selected
   accelerated operations with exact software fallback/ordering.
   ET4000/W32 can reuse confirmed compatible ET4000 family code.
4. Preserve performance backlog: v0133 Paintbrush actual selected
   pixels lag mouse vs MS VGA (black pencil marks on white image,
   fast drag/place). Neither has dashed outline; no fake outline fix.
   v0137 planar exhaustive DOS slow. Extend portable block/mask
   routines and compare like workloads. Emulator measurements are
   useful for functional and controlled relative responsiveness,
   not proof of real card speedup. Bare metal measurements separate;
   all hardware testing so far emulated.

## Evidence and build commands

See VALIDATION.md and handoff/evidence/. Host suite:
`make -f makefiles/Makefile clean && make -f makefiles/Makefile test-all`.
Native `sh windows/win31/build-palwin31.sh` with Watcom; use complete
map audit and Enhanced only when native changes warrant. DOS palette
`sh dos/build-planar.sh`, PALPLAN 512 PALETTE and Q; native v0142 passed,
no repeat required for v0143. PALVGA.EXE reference report also passed.
