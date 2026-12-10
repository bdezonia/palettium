# Palettium engineering handoff — v0119

**Checkpoint:** December 1, 2026 (US Central); final native log dated 2026-12-02 UTC. **Status:** shared renderer generalization completed for implemented primitives; native 256-color Enhanced smoke test passed. User is taking a break and intends to begin a fresh chat. No v0120 code changes have been made.

## 1. Source of truth and snapshot instructions

This is the user's actual complete v0119 working tree from `palsrc(1).zip` (458 source/archive entries), not a reconstruction from incremental patches. Original source contents are unchanged. The added `handoff/` directory contains current status, test evidence, source and package manifests and a new-chat prompt. Historic README/patch documentation is preserved byte-for-byte; statements therein that native validation is pending or that v0116 is the latest Enhanced baseline are superseded by this handoff and the later user logs. No native binaries were built here. Git history is not in a working-tree source ZIP; retain the user's original repository and tags. Do not extract this complete snapshot over a newer working tree without reviewing differences.

Verify from the extracted root:

```sh
sha256sum -c handoff/PACKAGE-SHA256.sha256
sha256sum -c checksums/CHECKSUMS-v0119.sha256
make -f makefiles/Makefile clean
make -f makefiles/Makefile test-all
```

The v0119 patch manifest only covers that patch. The handoff source manifest covers all original entries. Historical patch manifests naturally need not match files subsequently changed. The original uploaded ZIP SHA-256 is `0f620f4ac6ae73858752f59b6f1586bbac0379be50efe579c3e25e65ab52f1fe`.

## 2. Project objective and engineering constraints

Build a reusable graphics-driver framework for Windows 3.1, Windows for Workgroups 3.11, Windows 95 and Windows 98. Implement software rendering once, add a small card-specific framebuffer/mode-init/banking/DAC backend, and use optional per-operation function-pointer hardware overrides. The four OS adapters should share code wherever practical. This is not a one-off Tseng driver. C89, Open Watcom v2 on Ubuntu, Win16 NE and DOS builds, 86Box with DOS 6.22 / Windows 3.1. Apache-2.0 and NOTICE retained. No VESA dependency; ET4000AX first, ET4000/W32 and S3 are intended later targets. Use fixed-width tags v0120, v0121, etc. Preserve existing Git history. User tests native builds; assistant tests host code and provides small incremental overlays. The user wants minimal repetitive manual tests and proactive general architectural fixes. Never promise background development.

## 3. Current validated baseline

- v0096/v0097 established combined Standard and Enhanced operation; enhanced mailbox change stopped Calculator/Clock minimize/restore hangs. DOS foreground return and native repaint were demonstrated in reference configuration, not arbitrary ownership transitions. Standard retains legacy mailbox; Enhanced uses 386 mailbox. Do not regress either mode.
- v0099 huge memory DDBs and v0102 monochrome realization fixed large Paint canvases and missing drawing cursors. v0104 ternary control blits resolved radio/check graphics. v0106 huge DIB transfer fixed color BMP export. v0108 nominal PS_INSIDEFRAME accepted (not full wide-pen rendering). v0110 owned 8x8 bitmap brushes solved Paintbrush colored text composition (red on black, matching VGA). See milestone notes and logs.
- v0111–v0119 generalized the shared renderer; user ran Enhanced smoke tests at each native-changing checkpoint; v0117 was a host-only conversion module and user ran its standalone test. v0119 user explicitly reported things look good. Latest log confirms mode 2Eh, 640x480, 512 KiB gate, successful hook installation/removal, E2 patterned-mask transfer and color drawing, zero rejected cursor shapes/mask mismatches, normal BIOS restoration. Known text reason 4 persists. See `handoff/VALIDATION.md` for precise evidence and limitations.
- Current native driver: PALWIN31.DRV, ET4000AX packed 640x480x256 on reference OEM VDD/grabbers. Common code handles ten formats; native screen remains 8bpp and memory DDB 1/8bpp. Do NOT advertise other depths yet. WfW 3.11, Win95 and Win98 directories are placeholders, not working drivers.

## 4. Architecture and implementation map

### Raw pixels, storage and hardware

`include/rgfx.h`, `common/rgfx.c`: RG_Device owns RG_Surface, RG_Ops drawing-level overrides, byte-access RG_VramOps and opaque vram_context. Each initialized surface selects immutable RG_PixelOps; seven storage tables serve ten formats: INDEX1/2/4/8/16, RGB555/565/888, XRGB8888, ARGB8888. Format callbacks receive device pointer, byte row offset, pixel index; typed pointer permits access to existing opaque byte context without a self-reference. Packed 1/2/4-bit pixels MSB-first; aligned multibyte pixels little-endian. Use rg_offset for offsets and promote multiplication before it occurs (Win16 unsigned/int are 16-bit). rg_pixel is unsigned long, at least 32 bits (64-bit on LP64 host, 32-bit Watcom). Mask explicitly to storage width; no shift by 32 on 32-bit long. Do not mutate surface.format after initialization; reinitialize. Preserve byte callbacks for banked/segmented memory, never manufacture a flat pointer. Keep bounds/clip/overlap handling and fast INDEX8 optional fill_row/blit_row. Distinct devices aliasing storage require caller normalization. Hardware acceleration independent of storage and color model.

`common/rg_hardware.c`, `hardware/tseng/et4000ax/`, `hardware/sim_bank/`: mode selection and VRAM transport, palette/DAC, banking and optional acceleration. Native hardware palette API limited to 256 indices. Actual ET4000AX packed modes 640x400 and 640x480 at 256 colors tested in DOS; native activation restrictions narrower. Planar VGA is not packed INDEX4, needs distinct storage mapping. No current native direct-color mode support.

### Shared drawing

`rg_gdi_rop.c`: full-width ROP2/3 using storage masks; byte wrappers remain. Raw storage semantics include RGB555 high unused bit, XRGB unused byte and ARGB alpha bits. `rg_objects.c`: full-width physical pens/brushes, 8x8 owned tiles; mono masks and hatches; logical palette constructors remain legacy convenience. Physical brush size 276 bytes on Win16 (formerly 84); host size differs. `rg_gdi_output.c`: supported lines/polylines, scanline and rectangle geometry, all 16 ROP2, clipping; coverage is partial GDI, not complete polygon/wide-line support. `rg_gdi_text.c`: monochrome glyph bytes interpreted independently of destination; horizontal runs delegate to fill operations, colors full-width. `rg_cursor.c`: raw AND/XOR and saved-under full-width; transparent pixels skip access; no alpha blending. Keep cursor ownership, exclusion, batching, timer and mailbox logic intact.

### Color interpretation and transfers

`include/rg_color.h`, `common/rg_color.c`: independent RG_ColorModel encode/decode, RG_RGBA intermediate, indexed lookup/match callbacks with borrowed stable context; 256-entry helper but INDEX16 callbacks can support 65536. Direct color models interpret channel bits; semantic conversion canonicalizes unused bits, preserves/interprets alpha as documented, not alpha blending. `rg_color_blit.c`: explicit translated ROP3 via `rg_gdi_blit_translated`; preflight full jointly clipped source before writes, then convert again as drawing; deterministic side-effect-free callbacks and stable palettes/data needed. Explicit translation supports different palettes even same format; raw copies preserve bits and bypass conversion. Source-independent ROPs avoid translation. Same-device overlap supported; separate devices aliasing memory unsupported. Patterns must already be destination-translated pixels. Native build does not yet link/invoke RG_ColorModel wrapper. `rg_gdi_blit.c`: shared clipping/traversal and mono mappings; INDEX1 to other formats: 0 selects physical text/foreground, 1 background. Other formats to INDEX1: equality to source background maps to 1, else 0. These GDI policies are not general RGB conversion. `rg_palette.c`: legacy Win3.x system palette, logical/physical mapping and INDEX8 remap. Do not conflate system palette with universal color model.

### Native adapter

`windows/win31/palddi.c`: FAR PASCAL exports, GDI wire structures, segmentation, DRAWMODE and COLORREF translation, huge bitmap handling, text and brush decoding, cursor exclusion, bounded trace. `pal_win16_device` normalizes screen tokens and memory DDBs into RG_Device. Huge DDBs use row-segmented mapping; huge raw DIB stream is contiguous and does not use DDB row-padding scheme. `pal_gdiinfo.c`, `pal_pdevice.c`, `pal_enable.c`, `pal_screen_host.c`, `pal_screen_ddi.c`, `pal_et4k_session.c`, `pal_vdd.c` handle advertisement, lifecycle, hardware/session gating, native drawing bridge and enhanced video ownership. `pal_cursor16` and 386 mailbox manage compositing and notifications. Maintain actual GDI-owned structure layout when changing private objects. No USER/GDI import dependency in display driver before startup; KERNEL-only audit, resident hook requirements. Never use Watcom reserved identifiers (e.g. huge/near/far). Do not do DOS/file I/O from interrupt callbacks. Native donor VGA startup resources and OEM VDD/grabbers are locally supplied, not redistributable in this handoff.

## 5. Work queue (v0120 onwards)

### Priority A — Paintbrush spray-can draws nothing

Reported by user at v0112 while trying white on black; unknown onset, not established as a regression of generalization. Code evidence: `pal_win16_pixel_impl` in palddi.c (~2300) validates ROP2 but calls `pal_screen_host_pixel` exclusively; its comment explicitly refuses other devices. Pixel @9 uses null DRAWMODE for reads and returns failure sentinel 0x80000000UL. `ScanLR` (~3180) similarly routes only to screen host and returns 0x8000u on failure. Current DDB binding exists for other operations. This makes memory Pixel/ScanLR plausible candidates, not confirmed causal evidence. Latest v0119 log shows PERF PIXEL=0, but no targeted spray-can reproduction in that run. Earlier v0112 log includes PERF PIXEL=1; not proof. Investigate actual DDI contract and trace target/coordinates/physical color/ROP2/read-write/result in a bounded manner; if appropriate generalize through `pal_win16_device` and shared pixel/scan functions, screen-only cursor exclusion. Include tests for 1/8bpp, huge DDBs, valid/invalid tokens, clipping, ROP2s, sentinel and read/write semantics. Avoid application-specific behavior, avoid changing unrelated primitives. If trace is needed ask for one focused Enhanced run; do not infer cause from absence of counters alone.

### Priority B — nonfatal text reason 0004

`palddi.c` near 1755: count==0 and no options & 2 (opaque rectangle) returns `pal_text_fail(4u)`. This is consistently recorded in normal Paint sessions without visible failure. Check the real Win16 ExtTextOut zero-count contract, possible valid no-op or measurement return, and test zero-count/no-opaque and zero-count/opaque separately, with correct return and no writes outside rectangle. Do not merely suppress the trace to claim a fix. Independent of generalization.

### Priority C — performance and cursor flicker

User reports flood fill extremely slow vs VGA and continuous cursor blinking. Text/menu display still slow (earlier text optimization improved speed). Prioritize profiling in native VM and identify Pixel/ScanLR/Output/BitBlt call distribution, cursor hides/shows, banking changes, and memory callback counts; existing shutdown counters help but are counts, not timings. Investigate general scanline algorithms and batching, not Paint-specific shortcuts. Preserve cursor saved-under correctness when batching. Use representative workloads and compare identical VM configuration; no claim of speedup from host timings alone. Add optimized per-format span read/write/fill/copy/ROP functions to RG_PixelOps where measured useful, amortizing function-pointer overhead, bank switches and bounds checks. Preserve RG_Ops hardware overrides. Avoid full bitmap temporaries or large Win16 near stack allocations. Consider precomputed translation tables only when explicit palette lifetimes/invalidation and memory constraints permit. For brush storage consider compact inline physical representation later, not prematurely. Maintain independent byte-layout regression tests.

### Priority D — broader native modes and adapters

After correctness/performance baseline: generalize OS-side bitmap decode and color negotiation deliberately, actual mode descriptors/planar backend support, hardware palette capacity, direct-color DIB/DDB, integrate RG_ColorModel when appropriate. First make complete and robust Win3.1/WfW shared adapter; independent startup resources/install and VDD ownership support. Demonstrate another chipset and hardware acceleration (ET4000/W32, S3). Investigate Win95/98 DDI requirements separately and build adapters using same renderer; do not promise simple binary portability or skip native tests. Keep common code free of Win16/ET4000 assumptions. See `docs/v0119-format-audit.md` for complete per-module audit.

## 6. Build, packaging and runtime procedure

Use Ubuntu repo `~/dev/palettium`, Open Watcom v2 environment (wcl/wlink/wasm/wrc). Host C89 suite from repository root. The combined native build runs compilation, resource binding and checks:

```sh
cd ~/dev/palettium
unzip -o -DD ~/Downloads/pal120.zip # next incremental patch, not yet created
sha256sum -c checksums/CHECKSUMS-v0120.sha256
make -f makefiles/Makefile test-all
sh tools/build-palwin31-complete.sh ~/Downloads/vga.drv
```

The pal120 example is a future convention, not a delivered patch. Actual driver at `tests/exes/PALWIN31.DRV`. Copy newly built/resource-bound driver to VM `C:\WINDOWS\SYSTEM\PALWIN31.DRV` (verify version/copy before testing). Back up SYSTEM.INI; retain donor VGA driver and snapshots. Existing validated reference keys (merge, do not replace entire INI):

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

Normal defaults: RenderTrace=0, HangTrace=0, CursorTimer=1, CursorScanBatch=1, EnhancedRuntime=2, CursorMailbox386=1 (Enhanced only), MaskTrace=0, ControlTrace=0, SaveTrace=0, DrawColorTrace=1. Avoid enabling verbose trace unless targeted; logging changes timing. Timer=0 makes pointer lag and altered batching can reproduce hangs; do not use routinely. Full-screen DOS Alt+Enter is Enhanced-only; do not expect Standard to toggle. Use WIN /B for Enhanced and WIN /S for Standard when justified. Save C:\PALBOOT.TXT before next launch overwrites it; BOOTLOG.TXT and PALWATCH.TXT only when relevant. No need for repeated Standard+Enhanced smoke tests of shared drawing changes. Native smoke tests are not complete correctness tests, and host tests cannot establish Win16 ABI/VDD behavior. On hangs restore snapshot after recovering logs; do not live-unload driver.

Packaging: existing `make-source-zip.sh` captures tracked + nonignored untracked working-tree files into `~/Downloads/palsrc.zip` and validates archive. For incremental patches keep original relative paths; create new ZIP and tar.gz directly from changed files; include updated README, docs, patch-notes and SHA-256 manifest. Short names `pal120.zip` and `pal120.tar.gz`, fixed-width v0120 milestone tags. Verify actual files and archive integrity before linking. ZIP member timestamps timezone-naive; use `unzip -o -DD` so local extraction time avoids future-mtime warnings. For release archives consider backdating UTC ZIP member timestamps by one day; source checksums unaffected. Do not distribute fonts or proprietary donor resources. Do not rebuild or change source in this handoff.
