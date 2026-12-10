# Palettium — v0133 development handoff

Checkpoint: December 2, 2026. **v0133 is the stable native Enhanced-mode baseline.**
This is a source snapshot and documentation handoff, not a new driver release.
Read this file, `VALIDATION.md`, the root README, `docs/v0119-format-audit.md`,
`docs/v0131-block-storage.md`, `docs/v0132-mask-rows.md`, and
`docs/v0133-lifecycle-segments.md` before modifying code. Older documents are
historical; their pending-test statements may be superseded by VALIDATION.md.
`HISTORY-v0119.md` preserves the previous handoff, not the current work queue.

## 1. Project mission and working conventions

Palettium is a reusable Apache-2.0-licensed C89 graphics-driver framework for
Windows 3.1, Windows for Workgroups 3.11, Windows 95 and Windows 98. Build small
card-specific mode/framebuffer/bank/palette implementations and reuse the
software renderer across all four OS adapters. Optional hardware acceleration
must override individual operations without duplicating the renderer. Do not
make Palettium an ET4000-only driver. Avoid VESA; use chipset-specific native
mode programming or verified card BIOS modes. ET4000AX is the reference card;
ET4000/W32 and S3 are candidates for later variants/second backend. Do not
assume every ET4000AX card has a high-color RAMDAC or supports a desired mode.
Verify hardware capabilities and actual mode/layout before advertising them.

User builds on Ubuntu at `~/dev/palettium`, with Open Watcom v2 and 86Box
(MS-DOS 6.22 / Windows 3.1). Assistant host tests are C89 Linux tests; no actual
Watcom or VM execution in this environment. User does real native builds/tests.
Use Enhanced mode for routine tests, Standard only when changes affect it or
when specifically validating a stable cross-mode milestone. Do not ask for both
on every small renderer change. Ask whether correct driver and fresh PALBOOT.TXT
were copied before elaborate troubleshooting; v0131 duplicate log was an old log,
not an old installed driver. New boot markers identify the build; update marker
in `windows/win31/pal_driver_entry.c` for each new version.

Keep fixed-width tags v0134, v0135, ... (no dotted versions); incremental
patches should contain only changed/additional files at original paths, updated
README/docs/patch notes, SHA-256 checksums. Build fresh short-name ZIP and tar.gz
from source, verify both; never merely rename an earlier archive. Preserve UTC
extended ZIP timestamps with `tools/pack_utc.py`; extract with `unzip -o -DD` to
avoid timestamp warnings. Do not distribute proprietary donor/VDD/grabber/ROM/
Microsoft application binaries or font files. Maintain clean source structure,
proactive context-length monitoring and reproducible handoffs.

## 2. Current implementation and native scope

- Shared renderer implements ten storage formats: INDEX1/2/4/8/16, RGB555,
  RGB565, RGB888, XRGB8888, ARGB8888. All implemented physical drawing primitives
  have format-general host paths; this is not complete GDI/DDI coverage.
- `include/rgfx.h`, `common/rgfx.c`: RG_Device, RG_PixelOps, RG_Ops, RG_VramOps,
  raw operations and clipping. Immutable per-format storage dispatch; hardware
  override precedence. Offsets at least 32 bits; no Win16 pointers in common API.
- `common/rg_gdi_{rop,blit,output,text}.c`, `rg_objects.c`, `rg_cursor.c`:
  full-width ROP2/ROP3, pens/brushes, 8x8 patterns, geometry, raster-font glyphs,
  saved-under cursor, mono masks. Explicit `rg_color.c` / `rg_color_blit.c`
  semantic conversion (all 100 format pairs host-tested); no implicit palette
  reinterpretation in raw operations. GDI mono transfers are mask semantics,
  not general RGB conversion. `rg_palette.c` is Win3.x 256-entry policy.
- `common/rg_hardware.c`, `hardware/tseng/et4000ax/`: lifecycle, actual mode,
  bank/DAC, platform port/aperture callbacks. Existing ET4000AX packed 640x400x8
  (BIOS 2Fh, 256 KiB) and 640x480x8 (2Eh, 512/1024 KiB) paths. DOS reference
  validated 256/512/1024 KiB; Windows experiments have narrower gates.
- `windows/win31/palddi.c`: native GDI DDI wire adapters, screen/memory binding,
  COLORREF/DRAWMODE, object/font decoding, DIB and DDB marshalling, cursor exclusion,
  native diagnostics. `pal_bitmap.c` and `pal_bitmap_device.c` handle logical
  huge-DDB selector mapping with per-operand cache; huge DIB raw streams are
  distinct from row-segmented DDBs with selector padding.
- `pal_gdiinfo.c`, `pal_pdevice.c`, `pal_screen_host.c`, `pal_screen_ddi.c`,
  `pal_enable.c`, `pal_et4k_session.c`, `pal_vdd.c`, `pal_et4k_win16.c` handle
  capability advertisement, validated activation and native hardware services.
  `pal_cursor16.c` / assembly hooks maintain cursor and Enhanced notifications.
- Native screen currently INDEX8 (reference 640x480x256); DDBs 1/8bpp only,
  including huge bitmaps; supported DIB operations narrower than host formats.
  Windows 3.1 Standard and Enhanced share PALWIN31.DRV; last current smoke
  test Enhanced, prior Standard validated at older milestones. WfW/95/98
  directories are placeholders, not completed drivers. Donor startup resources
  and OEM VDD/grabbers still required. Independent installation/resources and
  broader VDD ownership/switching not complete. Preserve original DDI ABI and
  KERNEL-only import audit; do not introduce USER/GDI startup dependencies.

## 3. Progress since v0119

| Version | Result / key change |
|---|---|
| v0120 | Shared Pixel and ScanLR, Win16 ordinary/huge 1/8bpp DDB support, bounded point traces. Flood fill faster; spray still failed, no Pixel writes reached driver. |
| v0121 | PC_SCANLINE advertised (GDIINFO 000A); PALPIX probe shows ordinary/huge DDB point dispatch and physical readback. |
| v0122–23 | Aggregate operation profile identifies spray E2 screen<-mono mask blits; v0122 link overflow fixed by diagnostic code section. |
| v0124 | Retain logical RGB solid brush intent; ordered 8x8 monochrome dithering fixes empty dark-gray spray mask. Native white/red spray succeeds; saved BMP comparable to VGA. No app-specific hack. |
| v0125 | Win16-local diagnostic far gateways and map capacity audit; native verified. |
| v0126 | Cache ScanLR dispatch/row; zero-count/no-opaque ExtTextOut correctly returns no-output sentinel without false reason 0004 error. Native log clean. |
| v0127 | ScanLR reads cursor saved-under for nontransparent covered pixels, retains draw serialization; no hide/redraw required for reads. 10926 native scans, fills somewhat faster, cursors fine. |
| v0128 | Cache clipped glyph row/pixel dispatch, incremental font offsets, preserve hardware fill/pixel overrides. File Manager text much snappier, Write/Notepad typing better than acceptable, menu improvement uncertain. |
| v0129 | Seven byte-aligned format binary row kernel, callback COPY specialization; desktop movement noticeably improved and page scrolling good, line-at-a-time arrow scrolling still slow. Large selection drag severe. |
| v0130 | Cache logical selector window per huge DDB operand; native functional, little visible drag improvement. |
| v0131 | Optional block read/write hooks in RG_Device, bounded scratch row transfers, ET4000 and Win16 providers. Native functional; rectangular selection may be somewhat better, lasso still slow. |
| v0132 | Packed INDEX1/2/4 byte-row fill; cache mono/color rows and packed mask bytes for 18 directed mixed binary pairs; skip unchanged pixels. Build version marker. Primary segment overflow prevented native link. |
| v0133 | Relocate cold lifecycle orchestration into PALINIT_TEXT; retain v0132 rendering. Native link/runtime passed, selection and actual pixel dragging/placement now usable; lag remains. |

See `VALIDATION.md` for detailed evidence, counts and historical caveats. All
performance comments are qualitative unless explicitly storage-access counts;
none are measured native elapsed-time speedups.

## 4. Most recent native evidence and segmentation

`evidence/v0133-PALBOOT-20261202-222704.TXT` explicitly identifies v0133,
Enhanced runtime 2, 512 KiB VRAM, native mode 2Eh. 2591 BitBlt, 4926 scanline
Output, 404 polyline, 708 text, 5070 screen Pixel writes, 221 memory mono reads,
2074 cursor moves; all point failure counters zero, cursor rejects/mismatches
zero, repaint disable/enable balanced at 85, hook removed, BIOS restored.
`evidence/v0133-PALWIN31.map`: primary _TEXT 63613 bytes (1923 free), physical
secondary 8957 bytes (56579 free), DGROUP 24434 bytes. All imports KERNEL.

Win16 compact near-code/far-data build, with explicit adapter-local far
entry/gateway calls for resident diagnostic and lifecycle sections; secondary
segment contains PALINIT_TEXT, PALDIAG_TEXT, PALHOOK_CODE. No shared-platform
segmentation dependencies. Keep public FAR PASCAL DDI entries and hot renderer
and interrupt paths in primary; avoid global compiler memory model changes.
Cold code can move further, carefully checking generated helper calls and
callback conventions. The map audit checks physical extents, required named
sections outside primary, warning under 4 KiB; it cannot prove ABI correctness.
Native code growth is a real constraint. Do not do DOS/file I/O in IRQ callbacks;
maintain resident fixed/preload segment and KERNEL-only import audits.

## 5. Next development phase (v0134 onward)

**Advance native graphics capabilities rather than continue indefinitely with
incremental 256-color optimizations.** Start by auditing the live Win16
format/mode capability boundary (not another rewrite of already generalized
common raster code). Choose a concrete additional native format/mode that can
be independently verified on a supported hardware configuration. Establish
its actual pitch, VRAM requirements, plane organization, palette/DAC semantics,
DDI capabilities and ownership. Work in small testable milestones; prefer host
or DOS probes before risky mode changes. Do not advertise unsupported depths.
No specific new depth or chipset has yet been selected by the user; justify
choice using card and OS capabilities rather than guessing. Do not assume
packed INDEX4 means VGA planar memory: plane mapping and access semantics are
separate work. Direct-color modes require actual compatible hardware/RAMDAC.

The v0119 audit remains relevant: native GDIINFO/PDEVICE/host/session selection
is INDEX8; native bitmap validation, objects, colors, DIB/DDB and pattern paths
still have 1/8bpp assumptions. Build does not link explicit semantic color-model
conversion modules into the native driver. Integrate where required, not by
silently treating GDI mask operations as color conversion. Check palette size,
RGB channel layout and unused bits; preserve the current mode's compatibility.
Then additional ET4000 modes/variants, second chipset (demonstrate backend reuse),
WfW 3.11/Win95/Win98 adapters, optional hardware acceleration. Reuse Win3.x code
where supported, but verify actual OS DDI and VDD requirements before promising
binary compatibility. Finish driver coverage and independent install/resources
along the way. Maintain native acceptance tests and host regressions.

## 6. Explicit retained performance backlog — do NOT lose this

The user compared Microsoft VGA.DRV against Palettium v0133 in Paintbrush,
on a black-pencil-on-white-background image. **Neither driver maintains a
dashed outline during dragging.** On Microsoft VGA the selected image pixels
track the cursor rapidly, never fall behind, and placement is easy. Palettium
v0133 now displays actual dragged pixels, selection/paste is usable, but the
pixels lag the cursor. User says eventual substantial improvement is required,
not demanding it now. Absence of dashed outline alone is compatible behavior,
not a reason to invent an outline-rendering fix. Do not claim VGA parity.

Benchmark comparable same-VM configurations, image, tool (lasso vs rectangle),
selection size (earlier 75x75 and 300x300), movement/placement, and quiet traces.
Record elapsed times/interaction latency with a controlled native workload when
possible, not merely function counts. Current block operations reduce callback
counts substantially, not proven proportional speed gains. Earlier profile
`evidence/v0131-PALBOOT-20261202-215559.TXT` showed large mixed ROP22/E2 and 927
long mono COPY spans; v0132 targets those paths, validated in v0133. Existing
OpTrace groups by operand, ROP, size bucket and result, counts not timings;
no drops in that session. Trace comparisons should isolate the actual activity.

Candidate shared improvements (not current commitments or completed work):
- Use block callbacks for mixed mono/color transfers, packed/patterned operations,
  remaining ternary ROP3, text/cursor/DIB where measured useful. Current block
  acceleration only matching byte-aligned binary transfers; mixed mask loops
  still use scalar storage callbacks. Packed fills use byte-row helper.
- ET4000 aperture blocks currently tight volatile byte loops. Evaluate safely
  aligned word/dword copy and other portable block providers; preserve banks,
  overlap, row padding, selector boundaries and valid storage lifetime.
- Look at high-frequency cursor updates, per-pixel/row overhead, bank selection,
  line scrolling. Use controlled measurements to distinguish causes. Avoid large
  Win16 stack temporaries. Prefer software baseline improvements for all cards,
  not hiding slow default code behind accelerator-specific shortcuts.
- Residual menu display and single-line scrolling; flood fill improved but not
  established VGA parity. No current correctness blocker from those symptoms.

Block hooks contract: optional synchronous RG_Device.read_block/write_block,
existing context, logical rg_offset, buffer, unsigned count 1..65535; no partial
success protocol, caller guarantees valid bounds, providers split internally,
no retained buffers or access to selector padding. Shared binary byte-row
kernel uses bounded 128-byte scratch chunks, direction-aware overlap, COPY
without destination read. Legacy byte/flat paths and hardware overrides remain.
Internal RG_Device and ET4K_Port layout changed v0131, clean rebuild required;
constructors must initialize new fields. See docs/v0131-block-storage.md.

## 7. Reproduce current baseline and next patch

On fresh extraction, package checksum verifies the snapshot (historical patch
manifests describe earlier exact patch content and are not full-tree manifests):

```sh
sha256sum -c handoff/PACKAGE-SHA256.sha256
make -f makefiles/Makefile clean
make -f makefiles/Makefile test-all
sh tools/build-palwin31-complete.sh ~/Downloads/vga.drv
```

The native script builds and binds locally supplied donor resources, checks
exports/imports/residency/map. Output `tests/exes/PALWIN31.DRV`; copy that file
into VM `C:\WINDOWS\SYSTEM\PALWIN31.DRV`. Keep original VGA driver and INI
backup, use disposable VM snapshots. Merge (do not overwrite unrelated settings):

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
EnhancedRuntime=2
CursorMailbox386=1
CursorTimer=1
CursorScanBatch=1
RenderTrace=0
HangTrace=0
PixelTrace=0
OpTrace=0
MaskTrace=0
ControlTrace=0
SaveTrace=0
DrawColorTrace=0
```

Start `WIN /B` for routine Enhanced test; `WIN /S` only for justified Standard
test. Earlier altered timer/batching combinations hung Enhanced: don't casually
toggle. Enhanced DOS return uses existing native repaint/hook route and OEM VDD;
Alt+Enter is Enhanced-only, not Standard. After exit copy fresh C:\PALBOOT.TXT
before next run overwrites it; include linker map after rebuild. Check build
marker first. Use targeted diagnostic traces only when needed; timing changes.
Never live-unload driver. On hangs use recoverable snapshot.

New patch convention (example, **v0134 not yet created**):
`unzip -o -DD ~/Downloads/pal134.zip`,
`sha256sum -c checksums/CHECKSUMS-v0134.sha256`, host tests, native build.
If headers/layout change, clean build. No need to re-run v0133 native merely to
start the new chat. Current handoff has no implementation modifications.

## 8. Package provenance and verification

Source is the user's supplied `palsrc(2).zip` (522 members). Before documentation
updates every v0133 patch checksum passed. Cross-check against final occurrences
of 111 paths in v0120–v0133 incremental patches: 102 present, all exact; 9 missing
historical map files restored from original patches. Earlier v0119 evidence and
handoff history restored where missing. Current v0133 log/map and original host
log included verbatim. Updated README, Win16 README, lifecycle documentation,
VALIDATION.md and added current handoff/prompt; no C/header/build-script changes.
Historical patch manifests intentionally unchanged (some README/validation hashes
now differ); verify the new package manifest instead. Host clean test-all attempt
was interrupted late by tool timeout (106 PASS); complete test-all rerun using
already compiled objects, exit 0, 150 PASS messages. Both logs included; not
claiming one uninterrupted clean run. Map audit passed on supplied v0133 map.
No new native compilation or execution performed here. Source-only archive;
no generated test executables, proprietary donor resources, ROMs or fonts.
