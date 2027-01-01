> **Archived through v0370.** These notes include superseded instructions. See the [current README](../../README.md) for the current build and project status.

# Palettium

Palettium is a reusable C89 graphics-driver framework for legacy Windows:
Windows 3.1, Windows for Workgroups 3.11, Windows 95 and Windows 98.
The aim is to implement a small hardware backend once and reuse shared
software rendering across OS adapters, with optional hardware acceleration.

## Architecture

- `RG_Device` represents a drawable surface; `RG_Ops` provides software
  pixel, line, fill and blit defaults with per-operation hardware overrides.
- Each surface selects an immutable `RG_PixelOps` table at initialization.
  Packed/byte-addressable pixel access and optional fast row operations
  are separate from the semantic pixel format and hardware overrides.
- `RG_ColorModel` selects semantic RGBA encode/decode functions independently
  of storage, with explicit physical-palette lookup/match callbacks. It
  supports all ten formats; explicit converted blits share the tiled ROP3
  traversal via a source translation callback.
- `RG_VramOps` supplies logical byte access to linear or banked storage.
  Framebuffer offsets are at least 32 bits; OS adapters handle segmented
  memory, platform I/O and native DDI conventions. Optional `RG_Device`
  block hooks let the shared binary row kernel transfer contiguous spans
  without per-byte callback overhead; byte-only backends remain supported.
- `RG_Hardware` manages hardware initialization, mode selection, palette,
  VRAM access, optional acceleration and shutdown.
- Shared GDI helpers provide clipping, raster operations, pens/brushes,
  text, palette translation and cursor composition. Chipset-specific mode,
  banking and DAC logic live outside the renderer.

See [hardware binding](../../docs/hardware-api.md) and the
[ET4000AX backend](../../docs/et4000ax.md) for engineering background.

## Current capabilities

| Area | Status |
| --- | --- |
| Shared raster | Indexed 1/2/4/8/16-bit, RGB555/565/888 and XRGB/ARGB8888 raw-pixel formats |
| Win3.x drawing | 1/8bpp memory bitmaps (including huge DDBs, validated in both Windows 3.1 modes), screen drawing, text, palette, huge DIB import/export (export runtime validated), and software cursor; partial DDI coverage |
| ET4000AX | Native packed 640x400x256 and 640x480x256, banked VRAM and DAC; 800x600x256 DOS-validated on the reference 512 KiB card; v0136 native Windows Enhanced desktop validated; no VESA dependency |
| S3 Trio64 (86C764) | Native DOS 640x480x256, 4 MiB VM, bank isolation and text restore validated in v0176; v0179 native 2D acceleration verified; v0182 Standard Windows startup/drawing/shutdown native-validated, v0185 optional engine native-validated in Standard; v0195 native Enhanced software desktop and five DOS round trips validated; v0196 Enhanced engine native startup/drawing verified, DOS return corrupt; v0197 native return still corrupt; v0198 callback-local rearm host-tested but native switching still failed, deferred |
| Windows 3.1 Standard mode | Combined driver v0102: Paint large canvas and drawing cursors, Calculator/Clock controls and shutdown validated; full-screen DOS return validated in v0096 |
| Windows 3.1 Enhanced mode | **v0133 native-validated baseline:** usable Paintbrush lasso selection/drag/place, faster fills, text and scrolling, block storage, packed fills and mixed mono/color masks; residual drag lag vs MS VGA remains an explicit performance target. See [current handoff](../../handoff/HANDOFF-v0198.md). |
| WfW 3.11, Windows 95/98 | Planned adapters, not working drivers yet |

The ET4000AX DOS backend has been tested at 256, 512 and 1024 KiB.
The Win3.1 experiments have narrower activation restrictions; see the
[Windows 3.1 README](../../windows/win31/README.md). These are development
builds, not general-purpose installable drivers. Use disposable VM snapshots.

## Repository layout

```text
common/        Shared C89 graphics implementation
include/       Shared interfaces
hardware/      Chipset and simulation backends
windows/       OS adapters and native build scripts
dos/           DOS hardware diagnostics
makefiles/     Host build and test recipes
tests/         Regression tests; generated host/Win16 binaries in tests/exes/
tools/         Build, verification and packaging utilities
docs/          Engineering documentation
patch-notes/   Release-specific changes and validation history
checksums/     Patch SHA-256 manifests
```

## Build and test

From the repository root (GNU make, C compiler and Python 3):

```sh
make clean
make test-all
```

`make test` runs the main host suite; `make test-all` also discovers
standalone `makefiles/Makefile.*` test targets. Existing commands using
`make -f makefiles/Makefile ...` are unchanged. For a single suite:

```sh
make -f makefiles/Makefile.win31native test
```

With Open Watcom configured (`WATCOM` and the native tools on PATH):

```sh
make native-all
make check-all
```

`native-all` rebuilds both donor-free display drivers, retained Win16,
DOS and Win386 diagnostics/control variants, and independently compiles
shared C for 16-bit and flat 32-bit targets plus staged OS adapters.
It is not a native runtime or installation test. All work stays on the
build host; no VM state or SYSTEM.INI is changed. The build runner
continues independent jobs after a failure but exits nonzero if any
failed. Full output and failures are recorded in
`build/native-check/NATIVE.LOG`. `make native-list` lists the plan
without requiring Watcom. `make check-all` runs host tests followed
by the native build, sequentially; a failed host test stops it before
native builds. Use `make clean` separately when a clean build is
desired, not as a parallel prerequisite of `check-all`.

See [native master build](../../docs/v0240-native-master-build.md),
[Windows 3.1 build and runtime guide](../../windows/win31/README.md) and
[ET4000AX notes](../../docs/et4000ax.md). Compile-only checks do not
replace native link audits or actual VM testing. No Windows
3.11/95/98 driver build is claimed until those adapters exist.

## Roadmap

**v0228 (observable native VM lifecycle):** [PALLIFE.386](../../docs/v0228-native-lifecycle-probe.md) is a separate one-shot diagnostic for system and guest VM startup, with a public SHELL message on successful sequence. v0227 native builds/loader accepted; actual callback evidence pending. No display or video hook changes.

**v0227 (native system VM probe):** [PALSYSVM.386](../../docs/v0227-native-system-vm.md) independently checks Device_Init EBX against the public Get_Sys_VM_Handle service; no video hooks, mappings, or DRV changes. The original PALPROBE remains a loader-only control. Native Enhanced qualification pending.

**v0226 (mapping and page boundary):** [mapping transaction coordinator](../../docs/v0226-video-mapping.md) fences before ownership change and arms trapped routes after success, quarantines failures, and separates V86 page classification from exact decoded-byte emulation. No raw mapping or native hooks yet.

**v0225 (Win3.1 I/O boundary):** [host-tested VMM scalar adapter](../../docs/v0225-win31-io-adapter.md) resolves current VM bindings and dispatches byte IN/OUT and atomic indexed word OUT; other encodings and live physical actions remain explicitly unconsumed. No native hook yet.

**v0224 (VM lifecycle):** [OS-neutral handle association](../../docs/v0224-vm-lifecycle.md) binds VM generations to independent owner slots, separates execution eligibility from saved presentation and permits explicit physical selection. No native VMM hooks yet.

**v0223 (per-VM guest dispatch):** [OS-neutral dispatch](../../docs/v0223-guest-vm-dispatch.md) connects the qualified IBM and ET4000AX profiles to owner-gated memory, ports and per-VM rational clock conversion. Recapture requires timing rebase; no physical fallback or VMM hooks yet.

**v0222 (native capability profiles):** [accepted v0221 evidence](../../docs/v0222-native-capability-profiles.md) confirms buffered DAC triplets, sampled register masks and routed replace latch retention on both tested 86Box boards, with explicit ET inverse-VR status bit7. Shared profile selection and owner integration validated; KEY remains unsupported.

**v0221 (consolidated native qualifier):** [PALVCTX QUAL](../../docs/v0221-native-qualification.md) groups DAC commit, sampled mask preservation, bounded status/AC, routed post-write latch and ET4000AX KEY observations into one real-DOS command per board. Native evidence pending; production driver unchanged.

**v0220 (virtual raster status):** [per-VM timing provider](../../docs/v0220-virtual-vga-timing.md) supplies normalized VGA status polling from elapsed virtual character clocks, exact VM binding, ordinary CRTC profile conversion and owner-gated AC reset. No hardware polling; scheduler conversion and native qualification pending.

**v0219 (private ET4000AX bank ports):** [chipset-bound guest ports](../../docs/v0219-et4k-guest-ports.md) add qualified 3CD byte I/O over the existing extension image with shared sequential bank validation and real owner-grant tests at all capacities. KEY transitions remain explicitly unsupported pending lifecycle qualification; no new native test.

**v0218 (private VGA ports):** [per-VM indexed port state](../../docs/v0218-guest-port-state.md) adds conservative guest register, AC/DAC and indexed-word I/O using existing saved images and owner gate. Connects port changes directly to guest memory decoding; host integration validated, native port qualification pending.

**v0217 (routed guest memory and owner gate):** [byte/latch routing](../../docs/v0217-routed-guest-memory.md) uses accepted native v0216 address evidence, adds explicit private mode-0 routed reads and restricted replace-write model, and an OS-neutral owner-gated byte access service with automatic saved-permission fault revocation. Host integration validated; no new DOS utility.

**v0216 (CPU location and latch provenance):** [PALVCTX ADDR](../../docs/v0216-address-provenance.md) separates candidate aligned/packed row/plane decode from fully resolved latch-aware addresses. Measures actual latch provenance using invertible whole-VRAM tags and independent prior-latch controls. Both native reports passed 28/28 locations and all controls: aligned layouts latch the unrounded CPU offset, packed ET chain4 latches the byte row.

**v0215 (mode 3 function-select correction):** [native findings and correction](../../docs/v0215-mode3-function-select.md). Both reference VMs revealed the same shared mode-3 OR error; IBM reference confirms the ALU must apply in mode 3. Fixed common datapath, expanded physical cases and independently restarted diagnostic phases. Both native reference VMs passed 68/68 writes, 260/260 reads and both mapping observations; differing chain4 placement/latches drive v0216.

**v0214 (physical guest-memory qualifier):** [PALVCTX MEMORY](../../docs/v0214-memory-qualification.md) compares real VGA byte writes and reads to the v0213 shared pipeline, with physical latch and empirical odd/even/chain4 address observations. Host validated; both native reports passed modes 0–2 but failed mode 3 OR; corrected in v0215.

**v0213 (guest video memory):** [shared resolved VGA datapath](../../docs/v0213-guest-memory.md) models all four write modes and both read modes, latch-aware scratch effects, private saved-image access and guarded sequential ET4K banks. Host validated under real owner switching; other CPU address organizations/native pipeline still pending.

**v0212 (cross-mode qualifier):** [PALVCTX CROSS](../../docs/v0212-cross-mode-qualification.md) tests direct captured BIOS 03/13 switching under the common owner manager; ET4000AX requires matching extension configuration before timing replay. Native IBM VGA and ET4K 1 MiB 03/13 cross-mode passed 4/4, release and text recovery.

**v0211 (standalone context qualifier):** [PALVCTX CONTEXT](../../docs/v0211-context-qualification.md) exercises two independent deterministic same-mode video contexts through four real owner-manager grants and release, with independent full-plane/latch and interrupted AC/DAC continuation oracles. Native IBM 256 KiB and ET4000AX 1024 KiB each passed 4/4 and release; text recovered.

**v0210 (shared composite context):** [video ownership transaction](../../docs/v0210-video-context.md) combines register/DAC, hidden phases, full raw planes/latches and guarded extension bank state with explicit scratch provenance under the shared owner manager. IBM VGA and all three ET4000AX capacities host-tested; no production VDD integration.

**v0209 (native access-phase qualifier):** [PALVCTX ACCESS](../../docs/v0209-access-qualification.md) tests actual interrupted DAC/AC continuation and guarded ET4000 bank restoration in 24 cases per board. Native IBM VGA 256 KiB and ET4000AX 1024 KiB passed 24/24 each; text recovery and exit zero.

**v0208 (hidden VGA access state):** [tracked AC/DAC phases](../../docs/v0208-hidden-video-access.md) records successful native ET4000AX v0207 tests (12/12); adds per-client access shadow and partial-transaction replay, plus a conservative extension inventory/bank restore boundary. New code host-validated only.

**v0207 (shared banked physical planes):** [ET4000AX plane context](../../docs/v0207-et4k-plane-context.md) extends the common engine to verified bank windows and an ET4000AX 3CD adapter, plus native PALVCTX extension inventory/qualification. IBM VGA v0206 and all 12 ET4000AX v0207 native cases passed.

**v0206 (standalone VGA context diagnostic):** [PALVCTX](../../docs/v0206-vctx-dos.md) tests independent physical plane/latch capture and restore in three BIOS modes, plus same-mode VGA register replay. Host workflow and native 86Box IBM VGA tests passed. Original diagnostic limited to disposable base VGA 256KiB DOS VM.

**v0205 (full base-VGA planes and latch experiment):** [sequential plane images](../../docs/v0205-vga-planes.md). Full 256KiB raw plane storage across text/chain-4/planar organization, verified temporary mapping, optional latch preservation with explicitly known scratch contents. Host mocks only, not a complete VM image; native probe remains pending.

**v0204 (VGA/ET4000AX context foundations):** [register images and packed memory transfer](../../docs/v0204-video-registers.md). Normalized VGA register/DAC capture and verified replay, read-only ET4000 extension inventory, full packed VRAM transfer with bank verification. Host mocks only; not a complete VM snapshot or native video-owner replacement.

**v0203 (shared exclusive video ownership):** [portable context policy](../../docs/v0203-video-ownership.md). Host-tested C89 manager with independent saved images, quiesce/capture/restore, failure latch and explicit reset/recovery. No native driver or probe changes; v0202 native probe still pending.

**v0202 (independent VxD loader probe):** [separate PALPROBE.386 milestone](../../docs/v0202-vxd-probe.md). Static, non-display, no hardware or VMM calls, no service IDs or API. Host-tested; native Watcom link and Enhanced boot pending. Existing display drivers unchanged.

**v0201 (original resources default):** [VDD/grabber direction and resource acceptance](../../docs/v0201-vdd-direction.md). Native v0200 S3 Enhanced software original-resource smoke and one DOS round trip passed; ET4000 original-resource native validation remains pending. Same shared profile for both chipsets. No VGA.DRV required for normal complete builds. S3 Enhanced acceleration remains deferred.

**v0199 (host-only resource audit):** [Win31 resource contract](../../docs/v0199-resource-contract.md). The metadata-only VGA reference inventory and structural audit begin the independent resource subsystem; native donor binding and VDD behavior remain unchanged.

**Current next phase (after v0198):** [resource and VDD/grabber independence, simpler installation](../../handoff/NEXT-PHASE.md). Native S3 Enhanced acceleration switching remains unresolved; user explicitly deferred OEM-specific fixes. Known software runtime v0195/v0196 S3Accel=0. v0200 changes the native version marker only; runtime behavior otherwise remains v0198. ET4000AX unchanged.

**Previous step (v0138):** [staged native display format policy](../../docs/v0138-display-format-policy.md) separates GDI plane/depth and fixed-color interpretation from the shared logical framebuffer.

**Previous step (v0137):** [VGA planar storage and DOS probe](../../docs/v0137-planar4.md) maps native four-plane memory to the shared packed INDEX4 interface. BIOS mode 12h DOS validation passed; Windows remains INDEX8.

**Previous step (v0136):** [opt-in Windows 800x600 trial](../../docs/v0136-win31-mode800.md) carries the DOS-verified candidate into the combined driver behind explicit experimental authorization. Default mode remains unchanged. Native 800x600 Windows desktop and switch log passed.

**Previous step (v0134/v0135):** [explicit native mode probe](../../docs/v0134-native-mode-probe.md) adds an opt-in ET4000AX 800x600x256 DOS test with fail-closed mode admission. Windows remains at the existing geometry/depth gates. Native DOS mode 30h and v0134 default Windows mode passed. [v0135](../../docs/v0135-dos-test-capture.md) keeps the graphics visible until Q and writes ET4KTEST.TXT for transfer.

1. Validate consolidated defaults and isolate Paint compatibility issues one
   at a time (see [large bitmap support](../../docs/v0099-huge-bitmaps.md)).
   Large canvas fixed in v0099 in both modes. [v0102](../../docs/v0102-mono-objects.md)
   corrects solid object monochrome conversion and resolves disappearing
   Paint drawing cursors in both modes.
   v0103 trace identifies 27 failed B8 control blits; [v0104](../../docs/v0104-solid-rop3.md) adds shared solid-pattern ternary ROP3 support; radio/check glyphs validated in Enhanced.
   Filled rectangles no longer hang in the reported Standard test; Enhanced geometric outlines and fills validated with v0108. [v0105](../../docs/v0105-dib-export.md) traces loss of colors during BMP export. [v0106](../../docs/v0106-huge-dib.md) addresses the confirmed refusal of the 120000-byte raw DIB transfer; native export validated.
   Previously missing outlines recovered in v0108; colored Paint text validated in v0110. Zero-count/no-opaque text sentinel corrected as a non-error diagnostic in v0126. Routine runtime tests use Enhanced
   mode only; test both modes for mode-sensitive changes or stable milestones.
   Text color investigation completed for the tested Paint case (see [v0107 color diagnostics](../../docs/v0107-draw-colors.md), [v0108 nominal pen correction](../../docs/v0108-insideframe.md) [v0109 monochrome text correction](../../docs/v0109-mono-text.md), and [v0110 bitmap pattern brushes](../../docs/v0110-pattern-brushes.md)). Generalize pixel formats before major performance work: [v0111 format dispatch](../../docs/v0111-pixel-dispatch.md), [v0112 full-width ROPs](../../docs/v0112-full-width-rop.md), [v0113 full-width objects and geometry](../../docs/v0113-full-width-objects.md), [v0114 full-width pattern tiles](../../docs/v0114-full-width-tiles.md), [v0115 full-width text](../../docs/v0115-full-width-text.md), [v0116 full-width cursor](../../docs/v0116-full-width-cursor.md), [v0117 color models](../../docs/v0117-color-models.md), [v0118 converted blits](../../docs/v0118-color-blit.md), [v0119 shared format audit and monochrome transfers](../../docs/v0119-format-audit.md). The common renderer supports all ten formats for implemented primitives; native Win16 DDI and ET4000AX mode support remain 1/8bpp and 8bpp respectively. Preserve the v0110 compatibility baseline. Known Paint spray-can failure (white on black, reported at v0112): [v0120 Pixel/ScanLR](../../docs/v0120-pixel-scanlr.md) implements both DDIs for ordinary and huge memory bitmaps via the shared renderer, narrows screen scan cursor exclusion, and adds optional bounded diagnostics. Native drawing and flood fill pass; spray still fails with zero Pixel write calls. [v0121 capability correction and API probe](../../docs/v0121-scanline-capability.md) advertises the required scanline bit and isolates GDI point dispatch; native point dispatch and readback validated, with spray still not reaching Pixel. [v0122 aggregate operation trace](../../docs/v0122-operation-trace.md) isolates alternative DDI paths without changing rendering. [v0124 monochrome brush dithering](../../docs/v0124-mono-brush-dither.md) addresses the empty-mask hypothesis from native E2 A/B traces and Paintbrush disassembly; host replay and native spray pass, saved BMP comparable to MS VGA. [v0125 Win16 code placement](../../docs/v0125-code-segments.md) expands the resident diagnostic segment and audits physical code capacity without altering shared APIs. Native v0125 link/runtime validated (4090 primary bytes free). [v0126 ScanLR and text diagnostics](../../docs/v0126-scan-text.md) reduces invariant scan work and preserves the zero-count no-output sentinel without logging a false failure. Native v0126 validated. [v0127 cursor read-through](../../docs/v0127-cursor-readthrough.md) validated natively with slightly faster fills and normal cursors. [v0128 glyph row dispatch](../../docs/v0128-text-row-dispatch.md) reduces repeated software glyph address and clipping work across formats; native v0128 text performance validated qualitatively. [v0129 byte-row blits](../../docs/v0129-byte-row-blits.md) extends the shared row kernel to all seven byte-aligned raw formats and specializes callback-to-callback COPY; native v0129 validated, with improved window movement and page scrolling but severe size-dependent Paint selection drag latency. [v0130 huge bitmap address windows](../../docs/v0130-huge-bitmap-window.md) avoids redundant segment division in native memory storage; native build/runtime passed; drag remains slow. [v0131 block storage](../../docs/v0131-block-storage.md) adds optional contiguous transfer callbacks to the shared byte-row kernel, ET4000 bank handling and Win16 DDB storage; native functional validation passed, lasso remains very slow and rectangle selection may be slightly faster. [v0132 packed fills and mono mask rows](../../docs/v0132-mask-rows.md) targets long packed spans and binary mixed-format transfers observed in OpTrace. Native v0132 link overflows the primary code segment; [v0133 cold lifecycle placement](../../docs/v0133-lifecycle-segments.md) preserves v0132 rendering and relocates startup/shutdown orchestration. Native v0133 passed; lasso dragging and placement now usable, but lag behind MS VGA. User confirmed VGA also does not maintain a dashed drag outline. Advance to native formats and OS adapters while retaining the explicit performance backlog in [HANDOFF-v0133.md](../../handoff/HANDOFF-v0133.md).
2. Finish driver coverage, hardening, independent resources and installation.
3. Reuse the framework for WfW 3.11, Windows 95 and Windows 98.
4. Extend chipset and display-format support and demonstrate hardware
   acceleration (ET4000/W32 is an intended early target).

## Development records

Apply ZIP patches from the repository root and verify their corresponding
`checksums/CHECKSUMS-vNNNN.sha256` using `sha256sum -c`. Historical
manifests describe the original release layout, not the current tree.
See [patch notes](../../patch-notes/), [engineering notes](../../docs/) and
[layout migration](../../docs/v0077-layout.md). The former cumulative README
logs are preserved as [historical reference](../../docs/history/), not current
build or installation guidance. New milestone history belongs in patch
notes; update this README only when its current descriptions change.

## License and attribution

Copyright (c) 2026 Barry DeZonia.
Palettium is licensed under the [Apache License, Version 2.0](../../LICENSE)
(`Apache-2.0`). See [NOTICE](../../NOTICE) for project attribution. When
redistributing Palettium or derivative works, comply with the license,
including its applicable attribution and notice requirements.

If you build a driver or other project based on Palettium, please also
acknowledge Palettium in your README or documentation. This is a request,
not an additional license condition.

Third-party software, firmware, OEM drivers and locally supplied Windows
resources are not covered by Palettium's license grant; their respective
terms still apply. Releases previously made available under MIT retain
those permissions. The [historical MIT license](../../docs/history/LICENSE-MIT-through-v0083.txt)
is preserved for reference; it is not an alternative license for new work.

For the complete donor-free Win16 build, run:

```sh
sh tools/build-palwin31-complete.sh ET4K
```

Use `S3T64` for the S3 target (Enhanced acceleration off). The original donor-resource audit remains available for comparison:

```sh
sh tools/build-palwin31-complete.sh --donor ~/Downloads/vga.drv
```

Copy `tests/exes/PET4K31.DRV` into the VM only after all checks pass.
Set `display.drv=PET4K31.DRV` in SYSTEM.INI from DOS; keep the existing
working mode and VDD settings. The new diagnostic log is `C:\PALLOG.TXT`.
See [driver naming and installation](../../docs/v0150-driver-names.md).

Win16 build maintenance: [v0123 diagnostic code segmentation](../../docs/v0123-code-segments.md) addresses the v0122 64 KiB `_TEXT` linker overflow while retaining the compact model.

### v0139 — staged planar Win16 DDB provider

The 1-bit × 4-plane memory DDB storage candidate now maps small and
huge selector layouts to the shared packed INDEX4 renderer. See
[layout rules and tests](../../docs/v0139-planar-ddb.md). Native Win3.1
advertisement and activation remain unchanged; live GDI layout and
physical-color encoding still require verification. No native retest
for this host-only step.

### v0140 — Windows VGA reference probe

[PALVGA.EXE](../../docs/v0140-vga-reference-probe.md) is a standalone Win16
GDI diagnostic for Microsoft's 640x480x16 VGA.DRV. Captures public
bitmap format, color mapping, raw small bitmap bytes and large bitmap
boundary/crop readback in C:\PALVGA.TXT. Native driver behavior unchanged;
no private DDI inspection or planar activation.

### v0141 — native VGA reference reconciliation

The v0140 reference probe passed on Microsoft VGA.DRV in Enhanced mode.
[Reference layout and color contract](../../docs/v0141-vga-reference-colors.md):
all five public DDB dumps decode with row-interleaved planes (corrects
the v0139 staged small layout) and one fixed color table. Palettium's
candidate driver-defined nibble PCOLOR is staged and tested; not live.
Next native work: explicit mode-12 fixed palette/attribute mapping.

### v0142 — explicit planar reference palette

[Palette programming and DOS probe](../../docs/v0142-planar-palette.md):
shared fixed16 color profile and generic VGA attribute/DAC mapping.
New PALPLAN PALETTE option checks identity mapping and displays a
compact reference swatch chart; original exhaustive probe remains.
Native Windows unchanged; DOS palette validation pending.

### v0143 — planar hardware lifecycle

Native v0142 DOS palette and screenshot passed. The
[mode-12 RG_Hardware backend](../../docs/v0143-planar-hardware.md)
composes the planar byte bridge and fixed palette into a transactional,
host-tested hardware binding. No live Win16 link yet. Current
development handoff: [v0143](../../handoff/HANDOFF-v0143.md).

### v0144 — staged Win16 planar screen host

[Planar screen admission](../../docs/v0144-planar-screen.md) connects the generic
mode-12 backend to a private 4bpp PDEVICE and fixed16 color model,
transactional publication, Pixel/ScanLR and exact token guards. Host-only;
the live INDEX8 validator explicitly remains unchanged. No native mode
advertisement. Next: shared screen/DDB/mono blits and physical objects.

### v0145 — staged screen/DDB/mono target routing

[Target resolver](../../docs/v0145-planar-targets.md) connects mode-12 screen,
4-plane small/huge memory DDBs and mono DDBs via the shared Pixel,
ScanLR and raw/mask/solid ROP3 paths. Correct overlap normalization and
checked selector layout; no new native activation. Next: physical
objects, DRAWMODE and tile realization.

### v0146 — staged planar objects and geometry

[Physical object and Output routing](../../docs/v0146-planar-objects.md) adds fixed16
pens/brushes, RGB-preserving mono dithering, cached planar/mono tile capture,
DRAWMODE resolution and patterned blits, rectangles, scanlines and polylines.
Host-only; native INDEX8 unchanged except marker.

### v0147 — DDI consolidation

[Architecture consolidation](../../docs/v0147-ddi-consolidation.md): one generic
DDI target adapter tested with both INDEX4 and INDEX8, one object pipeline
with explicit color policies; native and staged share dither and tile
resolution. Native link/map and Enhanced smoke test required.

### v0148 — native shared object realization

[Native realization](../../docs/v0148-native-object-realization.md) shares the
policy-based pen/brush realization and RGB tagging with both staged
profiles. No new mode or color-depth advertisement; native link/map
and Enhanced smoke pending.

### v0149 — scalable Win16 code segments

[Native code-model migration](../../docs/v0149-win16-scalable-code.md): large
code, unchanged far data, automatic per-module packing, mandatory map
and NE code reserve, no hand-written compact-model far gateways.
Native validation pending; shared renderer unchanged.

### v0150 — canonical driver and log filenames

[8.3 naming convention](../../docs/v0150-driver-names.md), current combined
ET4000AX Windows 3.1 target PET4K31.DRV, and common PALLOG.TXT.
Existing internal DISPLAY identity and driver behavior unchanged.

### v0151 — shared live DDI target binding

[Common target binder](../../docs/v0151-target-binding.md) for screen and
memory DDBs, retaining native optimized packed byte/block callbacks.
v0150 native log/map validated; v0151 native smoke pending. No new
native mode or capabilities.

### v0152 — Watcom compatibility correction

Replace a structure-valued conditional expression in the common target
binder with ordinary assignments. Native v0151 compilation stopped;
[v0152 handoff](../../handoff/HANDOFF-v0152.md) retains the same architecture.

### v0153 — Watcom keyword correction

Rename the binder callback table members small/huge to small_ops/huge_ops.
Native v0152 still reported E1016 on fast->huge. See the
[v0153 handoff](../../handoff/HANDOFF-v0153.md). No rendering changes.

### v0154 — shared memory alias normalization

[Common alias policy](../../docs/v0154-ddi-aliases.md) for native and staged
BitBlt after target binding. Native v0153 smoke confirmed; v0154 needs
native Watcom build/map and Enhanced smoke.

### v0155 — common resolved BitBlt dispatch

[Shared operation selection](../../docs/v0155-resolved-bitblt.md) for solid,
tile, binary and ternary transfers. Existing native fast paths retained.
v0154 native log validated; v0155 native smoke pending.

### v0156–v0159 — batched Win16 DDI unification

[One shared DDI pipeline](../../docs/v0159-ddi-unification.md): Output
geometry; object resolution and color policy; tile capture and DIB
color interpretation. No new native mode advertisement. One cumulative
native build/test requested rather than individual iterations.

### v0160–v0162 — native planar mode experiment

[One live screen host](../../docs/v0162-native-planar.md) for INDEX8 and
INDEX4; mode-12 platform callbacks reuse the same BIOS and aperture
services. Experimental16 is explicit and mutually exclusive with
Experimental800, retaining all existing Enhanced authorization gates.
Native Watcom/VM validation pending. No duplicate rendering implementation.

### v0163–v0165 — planar bitmap negotiation and storage speed

[Batch](../../docs/v0165-planar-bitmap-performance.md) retains RC_BITMAP64
for INDEX4, adds native-shaped huge DDB regression and logs, and
accelerates plane-major fills and block transfers with a common
packed/byte-aligned row ROP kernel. Native v0165 large color DDBs passed.

### v0166–v0167 — fixed-color DIB and shifted packed blits

[Batch](../../docs/v0167-fixed-dib-shifted-blit.md) addresses remaining native
monochrome resource bitmaps, with fixed-color DIB table conversion and
shared shifted block copies. Native v0167 Paintbrush and warning dialog colors passed; existing icons remain monochrome.

### v0168–v0170 — masked storage and planar cursor speed

[Batch](../../docs/v0170-planar-pixel-cursor-speed.md) adds one optional
masked logical-byte provider, VGA all-plane solid updates and shared
grouped cursor rows. Native performance retest pending.


### v0171–v0173 — plane-row ROPs, cursor and brush spans

[Batch](../../docs/v0173-plane-row-rop.md) keeps GDI common, adds optional
native bit-plane storage access, uses it for shifted and mixed ROPs,
cursor composition and brush scanlines. Native v0170 functionality
passed, wide strokes and drag still lag. Native v0173 retest pending.


### v0174–v0176 — S3 Trio64 DOS bring-up

[Batch](../../docs/v0176-s3trio-dos.md) adds original 86C764 identity,
reported VRAM, checked native OEM mode and banked aperture backend,
S3TEST INFO/DRAW. No changes to the ET4000AX Windows driver and no
S3 acceleration or Windows activation until DOS evidence.

### v0177–v0179 — S3 native 2D engine

[Batch](../../docs/v0179-s3-engine.md) adds synchronous engine initialization,
solid rectangle fill and overlapping screen-to-screen BitBlt for all
16 binary ROPs. Existing software handles other cases. Host test-all
passed; S3TEST ACCEL checks actual engine results against RAM oracle.

### v0180–v0182 — first S3 Windows display-driver target

[Batch](../../docs/v0182-s3-win31.md) shares Win16 selector/BIOS services,
adds gated S3 session and PS3T6431.DRV build. Same renderer and
PDEVICE publication, no engine in first Windows binary. Native
v0179 ACCEL passed; Standard-mode Windows startup test pending.

### v0183–v0185 — S3 Windows engine integration

[Batch](../../docs/v0185-s3-win31-engine.md) adds native word-port I/O,
opt-in engine, reversible GDI startup comparison and fault/workload
logging. Shared renderer unmodified. Host suite passes; Windows
engine validation pending.

### v0186–v0188 — first S3 Enhanced startup experiment

[Batch](../../docs/v0188-s3-enhanced.md) records v0185 native engine evidence,
centralizes S3 route policy, and adds a gated software-only Enhanced
startup probe with a live VDD API selector check. No hook or VM switching.

### v0189 — S3 Enhanced post-Enable diagnostics

[Batch](../../docs/v0189-s3-enhanced-isolation.md) records actual OEM
configuration and native logs; shares existing profile trace and
cursor options without changing rendering or video ownership.

### v0190 — S3 OEM interface evidence and legacy-bank prerequisite

[Details](../../docs/v0190-s3-oem-contract.md). One banked backend, two register schemes; reversible five-bank probe in experimental Enhanced mode. Standard/DOS unchanged. OEM private VDD state registration and callback not yet implemented.


### v0191 — integrated S3 Enhanced VDD lifecycle

[Details and next native test](../../docs/v0191-s3-vdd-bridge.md).
Resident private VDD ABI, shared notification hook, legacy bank checks,
non-clearing mode/palette reentry and coordinated failure/shutdown.
DOS/Standard retain existing banking and acceleration. Host tests and
sanitizers pass; native Enhanced desktop and shutdown validated. DOS
VM switching and the mode-restore callback remain unvalidated.


### v0192 — S3 Enhanced restore capture and video ownership

[Details](../../docs/v0192-s3-restore-capture.md). Correct private mode
callback bank state and recapture, guard temporary VDD hardware
borrowing, capture live register diagnostics outside IRQ context.
Native DOS return pending before Enhanced hardware acceleration.

### v0193 — S3 Enhanced screen backing

[Details](../../docs/v0193-s3-screen-backing.md). Preserve the entire visible packed surface across DOS ownership; keep the same software renderer and palette, with no foreground framebuffer copying. Native test failed: no capture or replay and the private mode callback was suppressed. Superseded by v0194.

### v0194 — S3 Enhanced authoritative screen shadow

[Details](../../docs/v0194-s3-shadow.md). Preserve one authoritative packed framebuffer during the software Enhanced session, independent of video ownership timing, with safe task-side replay. Native startup crashed before a log; superseded by v0195.

### v0195 — S3 shadow startup ordering

[Details](../../docs/v0195-s3-startup-order.md). Separate allocation and seed, observe the native-proven VDD registration and capture sequence before accessing the framebuffer. Native software startup and five DOS returns passed.

### v0196 — Enhanced S3 engine trial

[Details](../../docs/v0196-s3-enh-engine.md). Opt-in hardware fill and screen BitBlt with authoritative RAM shadow, physical startup oracle and engine rearm across DOS switches. Native Enhanced engine startup/drawing passed; DOS return corrupted.

### v0197 — accelerated mode capture

[Details](../../docs/v0197-s3-engine-capture.md). Capture engine gate/pitch before VDD 0D and verify mapping after engine rearm and replay. Native v0197 still corrupt; superseded by v0198.

### v0198 — S3 callback-local rearm

[Details](../../docs/v0198-s3-callback-engine.md). Prepare engine before private VDD capture, publish after verified replay and use callback-local software fallback on invalid mapping. Native switching still failed; deferred.

### v0229 — explicit native lifecycle query

The v0228 native build passed its static audit, but no message box was
observed. An independent optional PALQUERY.386 and DOS PALVMM.EXE now
provide an on-demand PALVMM.TXT report rather than a queued popup.
The probe observes lifecycle/control messages using a narrowly gated
non-video V86 multiplex interrupt, not an independent VDD yet.
See [native query probe](../../docs/v0229-native-query-probe.md) and
[handoff](../../handoff/HANDOFF-v0229.md). Keep current display/VDD/grabber
unchanged while qualifying the native boundary.

### v0230 — independent Device_Init startup marker

Native PALQUERY returned no response despite a statically correct
linked binary. PALMARK.386 is a separate, intentionally startup-stopping
diagnostic which tests native Device_Init and a direct system-handle
service without SHELL delivery or interrupt hooks. **Never keep
PALMARK installed for normal Windows use.** See
[procedure and evidence](../../docs/v0230-native-startup-marker.md).

### v0231 — controlled Win3.1 VxD packaging comparison

v0230 PALMARK was silent despite a verified installed binary and
correct SYSTEM.INI. Compare reference VxD structural metadata only,
and generate PALCOMP.386 from our exact original PALMARK code with
a one-object, sector-aligned Win3.x LE layout. This intentional
startup-stop experiment is not a display driver. See
[format comparison and native procedure](../../docs/v0231-win31-compatibility-pack.md).

### v0232 — native loader boundary validated; C89 query packaging

The v0231 PALCOMP diagnostic produced the expected system VM match
marker and orderly return to DOS, establishing native VMM control
dispatch and system VM identity. Reuse its proven LE format with the
original C89 lifecycle query code and verified state relocations
(PALQ32.386). See
[native query packaging](../../docs/v0232-native-query-pack.md).

### v0233 — native lifecycle qualified; observe shared VM registry

Corrected PALQ32 native report is PASS, including system VM identity,
DOS VM initialization, resident C89 state and V86 query. The host-only
Win3.1 observation adapter now exercises the real generation-based
VM registry across multiple guest lifetimes without publishing video
images, installing traps or granting any video access. See
[native evidence and next boundary](../../docs/v0233-native-lifecycle-registry.md).

### v0234 — native registry observer and multi-page LE

A separate opt-in PALOBS.386/PALOBS.EXE experiment connects the
real C89 registry to the native-proven Win3.1 VMM wrapper and
reports multiple guests, generations and teardown without video
grants. A bounded multi-page compatibility packer preserves the
proven LE layout. Actual Watcom build and native run pending.
See [native test and architecture](../../docs/v0234-native-registry-observer.md).

### v0235 — native multi-VM registry confirmed; scheduling notes

Native PALOBS v0234 reports proved two concurrently registered
DOS VMs, distinct generations, normal teardown and unchanged
surviving identity, with no missed or hardware events. Three
strict diagnostic refusals remain unexplained. v0235 separates
known-identity scheduling notices from registry readiness and adds
bounded exact event notes. See
[native evidence and focused follow-up](../../docs/v0235-native-scheduling-observation.md).

### v0236 — private VM backing storage

Native v0235 lifecycle observation passed with two initialized guests,
one clean teardown, unchanged survivor and zero missed/refused/hardware
events. New shared C89 lease/storage layer attaches real independent
VGA images invalid until qualified publication. A flat Win386 page
provider seam exercises 256KiB and 1MiB backing, bounded transfers and
retryable retirement; the native page-service bridge is the next step.
No changes to PALOBS, display drivers, configuration or video ownership.
See [storage architecture and next boundary](../../docs/v0236-vm-backing-storage.md).

### v0237 — isolated native VMM page-allocation probe

PALMEM.386 and PALMEM.EXE exercise real Win3.1 page-service calls
through the v0236 provider without hardware access or guest mappings.
Two fixed private blocks (256KiB and 1MiB) are independently sized,
zero-checked, filled, verified and retired in one initialization
diagnostic. Host regression and structural tests only until actual
Watcom/native verification. Keep ordinary video driver and VDD.
See [build, test and rollback](../../docs/v0237-native-page-probe.md).

### v0238 — per-VM backing lifetime integration

Native PALMEM v0237 passed: both blocks fully verified and released.
The new Win386 backing controller connects real invalid VGA image
storage to native VM create/stop/destroy with exact generation,
separate scheduling hints and retryable release. PALBACK opt-in
diagnostic checks independently allocated VM contexts and survivor
tags; it links no snapshot publication or hardware replay. Caller
chooses metadata pool size, shared architecture has no fixed limit.
See [next native test and architecture](../../docs/v0238-native-vm-backing.md).

### v0239 — qualified initial private video images

Native v0238 PALBACK passed with three independently backed VMs,
one clean guest retirement and unchanged survivor, zero faults or
hardware attempts. New C89 seed operations construct a complete
private VGA/ET4000AX image from a caller-qualified immutable template
or exact saved nonphysical VM. Copy all backing, verify after all
writes, clone private register/hidden/extension state, then require
separate publication/readiness and OS mapping. Host model coverage;
no native configuration change or test requested. The source of
the first authoritative system/guest image is the next boundary.
See [initial image seeding](../../docs/v0239-initial-image-seeding.md).


### v0240 — master native build and regression entry points

The root Makefile delegates to the existing host recipes. `native-all`
uses the real maintained native build scripts, including both complete
original-resource drivers, and independent Watcom 16-bit/32-bit
compilation of shared code and staged adapters, including v0239
initial image construction. `check-all` runs host then native;
`native-list` previews the plan. No native runtime changes. Report
native compile/link failures from `build/native-check/NATIVE.LOG`.
See [build workflow](../../docs/v0240-native-master-build.md).

### v0241 — native master compilation baseline

The user's real v0240 Watcom master build passed 133/134 jobs,
including both donor-free drivers and all 99 shared/staged 16/32-bit
compile checks. The sole failure was the original Win16 PALPROBE.DLL
source's trailing Markdown fence, now removed and guarded by a host
probe compile/logic regression. Also replace the flat-width W124
capacity comparison with an equivalent object-size round-trip check.
No native runtime or Windows configuration change. Actual post-fix
native result pending. See [native baseline](../../docs/v0241-native-baseline.md).

### v0242 — consolidate the original Win16 probe build

Real v0241 native master run again passed 133/134; prior source
syntax error and W124 warning are resolved. Sole remaining issue
was original Win16 PALPROBE.DLL startup/runtime linkage. Use the
same WCL DLL recipe as other native-passing ABI probes; source
export plus wdump check and stale-output cleanup. Both entry
points delegate to one recipe. No runtime change. See
[probe DLL repair](../../docs/v0242-probe-dll-build.md).

### v0243 — first authoritative system video image

User confirmed v0242's isolated DLL build repair working. Add
an explicitly authorized first-system bootstrap transaction to
the shared C89 owner/registry/mapping layers. Initial VGA/ET4K
capture reads real supported registers, committed palette and
all VRAM, verifies backing before any restore writes, then
deliberately normalizes hidden phases/latches at a qualified
startup boundary. Normal exact switching remains unchanged.
Platform must independently establish exclusive authority before
entry; host-model code, no Windows VDD replacement or configuration
change yet. See [system bootstrap](../../docs/v0243-system-bootstrap.md).

### v0244 — independent fresh DOS text VM seed

Build a small immutable firmware-compatible startup text seed only
during the authorized first-system capture, activate only after
the initial restore/arm succeeds. Retains approved active glyph
rows, mode/palette/extension state and measured video BIOS fields,
not the old screen or arbitrary VRAM. New guests with matching
verified BIOS state receive newly generated blank text pages,
approved glyphs and zeroed remaining backing, with whole-store
verification before publication. Reuses the ordinary C89 lifecycle,
map and restore layers. Host model only; real VDD authority,
firmware initialization and complete text display qualification
remain next steps. See [initial DOS text seed](../../docs/v0244-initial-dos-text.md).

### v0245 — isolated native VMM port trap milestone

Establish the actual Win3.1 I/O service boundary with a new opt-in
non-video PALPORT diagnostic. It uses Device_Init install/global
enable and per-VM local enable on one explicitly isolated E9h
test port; DOS byte-read challenges and independent generation/
counter reports verify callback delivery. All native bridge
register/stack and LE profile checks are host tested. Actual
Watcom and VMM results pending. No VGA I/O, memory mappings,
hardware writes or OEM VDD changes. Only run in a confirmed
disposable 86Box test VM. See [native trap boundary](../../docs/v0245-native-port-boundary.md).

### v0246 — isolated native V86 page map milestone

v0245 native PALPORT test passed all three reports with separate
guest generations and read counts. PALMAP now reserves one aligned
non-video V86 address with VMM at init, maps separate fixed backing
per guest, checks copied PTEs and actual DOS reads, and verifies a
NUL remap before release. No actual hardware/UMA/VGA mapping or
OEM VDD change. Host-tested candidate; real Watcom and VMM execution
pending. See [native V86 map boundary](../../docs/v0246-native-map-boundary.md).

### v0247 — replacement VDD resource registration boundary

v0246 real V86 page map and NUL revoke/free succeeded independently
across two guests. New shared VGA/ET4K candidate resource inventories,
Win31 startup reservation and registration gate, and the 14 VDD
service ordinals establish the concrete replacement resource boundary.
No hardware grant or runtime VDD emitted; native identity/decode
proof, actual native bindings and full service/producer/map contracts
remain. See [VDD resource boundary](../../docs/v0247-vdd-resources.md).

### v0248 — compile-only Win386 native resource shims

Bind the startup resource gate to seven fixed VMM service wrappers.
Check the reported Win3.1 VMM ABI and real system VM handle at both
init phases, require actual VDD identity/decode attestation, use fixed
resident callback relocations, retain exact partial counts and never
infer execution authority. No DDB or callback stubs are emitted.
The native master now includes both new staged translation units;
the host audit independently checks the shim instruction bytes.
See [native resource bindings](../../docs/v0248-native-resource-bindings.md).

### v0249 — VDD descriptor, control and callback completion boundary

Stage the original 56-byte Win386 DDB and 14 ordered service relocations.
Native control entry now dispatches copied registers into the C89
startup gate; actual platform lifecycle, board/ownership proofs, service
implementations, PM/V86 interfaces and page resolver remain required.
Private scalar I/O completion connects the live shared VGA/ET4000AX
dispatcher to the resident trampoline, requiring registration and
serialized current-VM proof. Unfinished callbacks cannot return as
success; documented fatal exit reserved for bring-up. No LE or
installable driver. See [entry architecture](../../docs/v0249-vdd-entry.md).

### v0250 — producer admission, VMM roster and V86 aperture fence

Reusable C89 whole-operation system producer leases and nonblocking
drain; seven compile-only native VMM shims and a roster-qualified
V86 closure/readback path. Requires a real external serialization
proof, never infers ownership from current-VM or critical state.
Local traps are requests, and PM aliases and the real display
producer protocol remain unresolved. No scheduler mutation or
raw access grant. No installable VDD or Windows configuration
change. See [fence architecture](../../docs/v0250-vdd-fence.md).

### v0251 — protected-mode cooperating producer protocol

Original register-only, versioned C89 client/server with HELLO,
ENTER/LEAVE and exact whole-operation leases. Native Win16 far
transport and Win386 private PM subdispatcher staged, not the
public VDD API. Loss/malformed replies quarantine; no implicit
retry or force-release. Actual endpoint, producer provenance,
scheduler scope and PM routing still require qualification.
Existing DRV unchanged. See [PM producer protocol and integration
audit](../../docs/v0251-pm-producer.md).

### v0252 — deferred display ownership transition

Reusable C89 queued voluntary selection with producer drain,
exact VM generation, latest-focus coalescing and full existing
map transaction. Private PM LEAVE now schedules a fixed Win386
global event; callback verifies scope, switches modeled routes,
and reopens producer only for a qualified system grant. Native
cancel/consumption bookkeeping and terminal failure, no blanket
VM suspension or timeout takeover. PM alias and actual exclusive
scope/router remain unresolved. Existing production driver
unchanged. See [deferred transition architecture](../../docs/v0252-vdd-transition.md).

### v0253 — private protected-mode aperture

Candidate private system-VM 64 KiB LDT selector on the existing
V86 high alias, without modifying KERNEL's shared selector.
Nonpresent allocation, verified physical PTE prerequisites for
open, drained-producer descriptor-first revoke plus v0250 fence.
Native scope, effective PM permissions, system V86 exclusion and
other PM aliases/ports still unresolved; no new raw page mapping,
client delivery or production VDD. See [aperture architecture](../../docs/v0253-vdd-aperture.md).

### v0254 — bounded physical aperture grant

Fixed Win386 physical A000 mapping into the actual system VM,
requiring fresh all-VM PTE closure, hardware/mode and persistent
route authority, exact physical readback before and after private
descriptor activation. Explicit terminal containment of partial
grant/revoke; no automatic recovery. Effective PM permissions,
nested and alternate routes still unproved; no production driver
or installation changes. See [physical grant architecture](../../docs/v0254-vdd-physical-grant.md).

### v0255 — rendering-operation intervals

Staged Win16/Win386 PM client/server v2 now admits one private
aperture/producer interval. ENTER verifies the mapping before
returning selector and token; exact completed LEAVE drains and
revokes before deferred focus selection. Logical system selection
keeps admission drained. Native scope/permissions, port/fault
routes and real DDI integration still require qualification.
See [render interval architecture](../../docs/v0255-vdd-render-interval.md).

### v0256 — actual Win16 descriptor observation

Staged PM transport checks LAR, LSL, VERR, VERW and actual
application CPL before exposing an ENTER selector. Failure is an
uncertain transport quarantine, not an implicit release. New
PALPSEL.EXE calibrates these checks in Win16 with application-owned
RAM (no VGA access or replacement VDD). Native high-alias,
physical port/fault and execution/lifecycle authority remain
unqualified; see [native route assessment](../../docs/v0256-pm-selector.md).

### v0257 — standard Win386 VDD ownership route

The documented resident VGA physical mapping and owner-only demand page
route replace the proposed production private-client-selector approach.
See [architecture and remaining integration](../../docs/v0257-native-vdd-route.md).
No change to the installed driver; selected-VDD integration is staged.

### v0258 — retire private selector experiment, resident capture/restore

The active route is the documented VDD ownership design. See
[the resident context adapter and prune instructions](../../docs/v0258-resident-context.md).
After applying the overlay, run `python3 tools/prune_v0258.py` before commit.

### v0259 — physical owner port route

Native scalar owner I/O reaches the resident backend and shared AC/DAC
tracker. See [route, limitations and scratch policy](../../docs/v0259-owner-ports.md).
Direct owner memory access requires a real scratch policy before native switching.


### v0260 — optional latch readback

Conditional direct CR22/GC04 capture removes the need for proven
scratch bytes on qualified controllers. All hardware defaults off;
see [scope and native LATCHREG test](../../docs/v0260-latch-read.md).


### v0261 — dynamic scratch provenance

ET4000AX v0260 native latch-register test rejected CR22 (0/16).
Monotone page/bank reachability tracks untouched canonical rows for
safe scratch selection from verified prior backing. See
[scope and next steps](../../docs/v0261-scratch-coverage.md).

### v0262 — chipset-neutral Windows owner context

Separate the common VGA scratch-coverage policy and the actual ET4000
bank decoder from the OS-specific context adapter. Both qualified
board models use the same Windows code, with a base-only build/link
regression guard. See [the boundary and qualification limits](../../docs/v0262-owner-map-boundary.md).

### v0263 — sparse packed-bank qualification diagnostic

Real DOS `PALVCTX PACKBANK ET4K 1024` samples all 16 packed banks
against independent sequential plane reads, with separate bank
selectors and untouched guard rows. Bounded to 15,360 graphics byte
accesses; no change to production routing. See
[diagnostic and requested one native run](../../docs/v0263-packed-bank-test.md).

### v0264 — native-qualified packed physical owner reachability

Real 86Box ET4000AX 1MiB PACKBANK passed in all 16 banks. The
board-local qualified byte-location and coverage decoder now handles
packed nonzero banks without changes to the Windows VDD code or
speculation about packed latch routing. See
[qualification and next architecture steps](../../docs/v0264-packed-owner-map.md).

### v0265 — shared ordinary layout transition policy

Revoke direct aperture pages before ordinary layout/pipeline writes
that would make their qualified row decoding unknown, preserving old
scratch provenance for remapping during the same owner epoch. Uses
the shared board decoder and actual VMM-shaped fence with no chipset
rules in Windows. See [transition scope and remaining gates](../../docs/v0265-ordinary-layout-transition.md).
Includes host stack-protector link-check portability fix.

### v0266 — closed-aperture configuration requalification

Separate configuration readiness from historical scratch coverage.
Fence before configuration entry and checked synchronous-reset
release; refresh standard mapping registers without touching
VRAM/latches or AC/DAC phases. Block direct page grants and capture
during unqualified configuration, including extended-board reset
without an established proof. See
[configuration scope, tests and next steps](../../docs/v0266-configuration-recheck.md).

### v0267 — prospective scratch admission

Common candidate row coverage preserves the last clean scratch group
before granting direct pages or changing active mapping; observed
post-OUT reach is rechecked before guest continuation. Direct,
requires-mediation, unproven and blocked decisions are distinct.
See [admission, limits and next mediation boundary](../../docs/v0267-prospective-scratch-admission.md).

### v0268 — bounded V86 byte instruction completion

OS-neutral normalized V86 decoder handles scalar byte MOVs with
16-bit addressing and optional segment override. Win31 private-page
adapter executes the exact decoded memory event on shared virtual
VGA state and advances normalized IP/register only on success.
Native client-frame acquisition/publication and physical-owner
mediation require further qualification; the native page hook is
still direct-only. See [scope and next native probe](../../docs/v0268-v86-byte-completion.md).

### v0269 — isolated native V86 retirement probe

PALRET.386 / PALRET.EXE stage an opt-in, non-video one-page
V86 test of the actual Win3.1 callback/client frame, exact two
byte MOVs, stable code alias and normalized-to-native retirement.
It is separate from the display/VDD code and requires a disposable
VM with a verified unused upper-memory page. See
[controlled build and native run](../../docs/v0269-native-retirement-probe.md).
Native qualification is pending; host mocks and fixture audits
do not prove the actual Win3.1 ABI.

### v0270 — native retirement initialization phase

v0269 responded natively but refused before any instruction fault.
v0270 performs PALRET's reservation checks at Device_Init, with no
early system/current-VM assumption; reports distinct reservation
details and actual claim/PTE observations without weakening the
page safeguards. See [native result and corrected probe](../../docs/v0270-retirement-init-phase.md).

### v0271 — early global reservation, late VM verification

The actual v0270 test found the fixed isolated D0 page already claimed
at Device_Init, despite the confirmed configuration. Reserve only a
globally unclaimed D0 during Sys_Critical_Init, require verified
ownership in the later system and exact guest contexts, and leave the
system mapping untouched. See [phase split and native evidence](../../docs/v0271-retirement-early-claim.md).

### v0272 — native backing and client-frame proof

The cold-boot v0271 report verifies the early reservation and hook,
but backing admission refused. Win3.1's native allocation and client
frame verification now avoid an undocumented supervisor-only PTE
assumption, retain exact provenance and present/writable/alias
proofs, and report individual allocation and client/ARM predicates.
D0 remains an isolated test, not a production dependency.
See [native evidence and proof changes](../../docs/v0272-retirement-backing-proof.md).

### v0273 — shared native client transaction

The matching v0272 PALRET native test passed both actual faults and
client register/IP retirements. The reusable Win3.1 client transaction
and staged private-page adapter now share its checked frame,
alias/closure and once-only event/publication logic, independent of
chipset and temporary D0 probe. Physical-owner mediation and real
native VDD routing remain pending.
See [native PASS and shared transaction](../../docs/v0273-native-client-transaction.md).

### v0274 — live sequential owner byte and exact scratch witness

A staged fenced resident byte operation now forwards actual
sequential VGA reads and writes, including independent extension
read/write banks, without reading stale backing or exposing a
new guest page. A latch-dependent write to the exact scratch
row uses bounded live latch dump/replay and updates the four-plane
witness. Direct admission can use an exact disjoint witness even
after every backing group is dirty. Production native page routing
remains DIRECT-only; packed/odd-even live mediation and actual
native owner-event wiring are pending.
See [live owner mediation](../../docs/v0274-live-owner-byte.md).

### v0275 — guarded native owner MOV transaction

The staged native owner instruction entry joins the live sequential
aperture operation to the same native Win3.1 client-frame and code
witness used for private byte completion. Pure MEDIATE admission,
rechecks after VMM closure and scratch repair, verified intermediate
client stores before IP-last, and terminal map/bus quarantine prevent
blind retry after a consumed physical event. Host-tested on both
VGA-family models; real production page hook is still DIRECT-only.
See [guarded native retirement](../../docs/v0275-live-native-retirement.md).

### v0276 — qualified routed live physical owner bytes

The staged live-byte transaction now reuses qualified aligned
and packed chain4 and bank-zero B800 odd/even board routes, with
separate direction-specific ET4K packed bank selectors and a
same-device optional resident B800 scalar transport. Actual reads
retain physical latches (no invented packed latch rule). Ordinary
replace writes update the exact scratch witness with no destination
preread. A000 bulk transfers are unchanged. Host-tested with native
frame/guard/retirement and reverse owner replay; real VDD router
remains DIRECT-only. See [routed live bytes](../../docs/v0276-routed-live-byte.md).

### v0277 — integrated VDD startup and page-hook composition

Shared resident startup now connects the global resource claim, late system
identity and port/hook installation, actual system image capture/replay, mapping
audit, native I/O, page routing and deferred switcher. The C page hook can
dispatch direct mapping, guarded physical owner bytes and private V86 bytes
when the native proofs are supplied. Both board models are host-qualified.
The actual selected native platform binding, public services, PM/V86 lifecycle
and LE link remain incomplete; this is not an installable independent VDD yet.
See [selected runtime integration](../../docs/v0277-selected-runtime.md).

### v0278 — VM lifecycle, ring-0 service ABI and resident link graph

The selected runtime can now integrate qualified firmware text seed,
per-VM allocation and BIOS/image initialization, private guest binding,
suspend/resume, stop/destruction and exact queued-focus cancellation.
Explicit missing text provenance permits system-only bootstrap, not invented
DOS startup data. Thirteen ring-0 VDD public service bridges and a checked
native PG_SYS page provider connect previously staged entry symbols.
The actual 32-bit freestanding C/assembly graphs on both board profiles
have six intentional unresolved symbols and no C runtime dependencies.
Native selected-platform authority, actual PM/remaining service and grabber
providers, shutdown and LE link still remain. See
[VM lifecycle and service integration](../../docs/v0278-session-services.md).

### v0279 — selected native entry and PM transport

The selected resident DDB now owns and binds its contexts before native
resource reservation, rather than leaving the three entry globals
unresolved. The PM API has checked client-frame transport (not a matched
API implementation); the V86 API is not advertised. The actual GNU
resident graphs for base VGA and ET4000AX now have only two explicit
dependencies, selected platform configuration and the unqualified
Windows 3.1 update-soon service. A shared source manifest defines a raw
Watcom link recipe. It requires both real implementations and emits
only a noninstallable raw LE. See
[selected native entry and PM transport](../../docs/v0279-selected-entry-pm.md).

### v0280 — concrete selected system-only VDD lab

Actual native VGA and 1 MiB ET4000AX board bindings, selected callback
provenance/current system roster checks, PG_SYS and VMCB client services,
native owner routes, explicit guest veto and original firmware VRAM/video
BDA shutdown restore. The restricted system-only candidate is a clean
single-CPU lab profile, not a general independent VDD. The strict GNU
link graph now has one unresolved service; the explicitly opted-in lab
graph fully resolves using a terminal unsupported-ordinal diagnostic,
not fake service success. Native raw build:
`python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab`.
Do not install the raw image. Actual Watcom/LE qualification and supported
service behavior remain pending. See
[concrete selected native system lab](../../docs/v0280-native-system-lab.md).


### v0281 — resident Watcom memory ABI

Native v0280 raw build exposed mismatched memory symbol decoration.
The resident C memory definitions now follow the callers' string.h
declarations and explicitly use Watcom's 32-bit register calling
convention. The VDD remains freestanding with no linked C runtime.
The raw build command and installation restriction are unchanged.
See [v0281 handoff](../../handoff/HANDOFF-v0281.md).


### v0282 — actual Watcom raw VDD and packed laboratory candidate

User's ET4000AX native raw link succeeds. The replacement-specific
packer audits the actual MAP, materializes zero BSS, preserves the
original VDD DDB/service table, and rebases 176 relocations into one
22-page permanent LE object (77 targets above FFFFh). The result
is PALVLAB.386 for a restricted disposable system-only boot, not a
functional replacement yet. See [native packing and boot test](../../docs/v0282-native-vdd-pack.md).


### v0283 — opt-in first-boot trace in the replacement VDD

Actual stock-VGA baseline plus v0282 PALVLAB boots to splash, then
exits before a fresh boot log. Explicit ISABugger-only debug build
preserves the actual VDD startup stage and first failure outside
guest video/memory; ordinary builds retain no trace I/O. Distinct
PALVDBG.386 candidate. See [trace and next test](../../docs/v0283-native-boot-trace.md).

### v0284 — early system cursor metadata

Actual v0283 native trace 63:03 identifies a terminal ring-0
Hide_Cursor refusal at most recent Device_Init. Shared service
admission now permits the documented cursor-presentation metadata
of the exact creating system lifetime after registration and before
physical owner publication; all access gates remain strict.
Further trace distinguishes ingress, admission/scope and execution
refusals. VGA and ET4000AX selected-host regression; native boot
still pending. See [v0284 startup services](../../docs/v0284-startup-cursor-services.md).

### v0285 — native entry state independent of text seed

Actual v0284 native trace 47:12 at Sys_VM_Init shows WIN.COM's
graphics logo precedes the protected-mode snapshot. Capture
mode-independent entry BDA and actual hardware, not assumed
DOS text state; strict guest text seed remains separate.
Entry BDA rechecked before first route publication. VGA and
ET4000AX selected platform tested from text and graphics;
native boot and correct DOS handback still pending.
See [v0285 entry state](../../docs/v0285-native-entry-video-state.md).

### v0286 — resident system-only grab registration

Actual v0285 trace 68:02 identifies the next public service
refusal, VDD_Get_GrabRtn. Correct the device-wide no-input
lookup with a permanent callback for the system-only lab:
unsupported grab attempts do not produce images or events.
Real DOS capture remains unimplemented. Preserve native
lifetime and live-runtime checks. Packer audits the callback
and address relocation, and 69:nn distinguishes runtime-gate
refusal. See [v0286 grab registration](../../docs/v0286-system-only-grab-registration.md).

### v0287 — protected-mode application notifications

Actual fresh v0286 trace 15:15 identifies Begin_PM_App
control refusal, past the prior grab-registration boundary.
Recognize both PM app lifetime notifications (15h/16h),
without treating applications as new video VM owners.
Qualified system start or application veto; end is an
informational no-effect notice. Both selected boards retain
all previous video ownership, capture and access gates.
See [v0287 PM app notices](../../docs/v0287-pm-app-notifications.md).

### v0288 — actual native display initialization page failure

Actual v0287 fresh stock VGA boot log reaches USER display
initialization, with 60:A0 trace at the hooked VGA page
callback. Retain exact page-route failure and already-read
PTE witness; trace 70..7D partitions ingress, scheduler/
scope, owner/admission, retirement and mapping alias audit.
No new access policy or extra VMM/hardware reads. Both
selected board regressions cover failure encoding and
unchanged quarantine. See [v0288 page evidence](../../docs/v0288-native-page-failure-evidence.md).

### v0289 — distinguish inactive physical VGA apertures

Actual v0288 display startup trace 75:00 proves owner layout
admission refused before direct physical mapping. A qualified
inactive VGA subwindow now has an explicit empty VRAM footprint
while remaining tracked as an exposed page for future mode
changes. Unknown layouts and all previous ownership, backing
and mapping proof gates remain enforced. Both selected board
tests pass. If still unproven, trace exact page and standard
register shadow. No installed filename or SYSTEM.INI changes.
See [v0289 aperture admission](../../docs/v0289-inactive-vga-apertures.md).

### v0290 — owner-map seed is part of fenced restore

Repeated verified v0289 native 75:00 with no valid shadow
diagnostic. A selected map seed must succeed before the restore
transaction publishes a physical owner; positive route
publication and page projection validate epoch evidence separately
from configuration stability. Missing epoch reports exact reason.
Both selected board injection regressions and native/packer tests
pass. Installed naming and repaired SYSTEM.INI unchanged.
See [v0290 owner-map publication](../../docs/v0290-owner-map-publication.md).

### v0291 — passive VGA reads and first owner loss evidence

Actual v0290 trace 7E:A0 green 05 confirms post-seed invalidation
rather than missing initialization. Qualify passive CRTC reads
on explicitly selected adapters with approved current readback;
unknown and contradictory operations retain existing refusals.
Preserve first causal I/O event, plus independent measured
System_Exit outcome in traced lab. Both selected board suites
pass. Unexpected native reboot remains unqualified; use backed-up
VM and cold restart after failed startup. See
[v0291 observation and handback](../../docs/v0291-owner-observation-and-handback.md).

### v0292 — inactive CRTC writes

The v0291 trace identified an inactive 03B4h selector write during
display initialization and a shutdown failure. Both selected VGA
models now check Misc and the active selector after inactive writes.
Data writes retain the pre-OUT fence. Desktop startup and normal
DOS return still require native verification. See
[inactive CRTC writes](../../docs/v0292-inactive-crtc-writes.md) and
[the test procedure](../../handoff/HANDOFF-v0292.md).

### v0293 — physical owner KEY sequence

The v0292 trace identified the ET4000AX KEY enable prefix. The
shared owner map now blocks access during a board-defined sequence.
Only the ET4000AX backend qualifies the active continuation and
checks Misc and bank. The traced lab build distinguishes shutdown
failure stages. See [v0293 diagnostics](../../docs/v0293-owner-key-sequence.md)
and [native procedure](../../handoff/HANDOFF-v0293.md).

### v0294 — Misc read during KEY enable

The ET4000AX backend permits one matching Misc read between the
two physical KEY writes. Access stays fenced through completion.
Traced shutdown now identifies outer control failures separately.
See [diagnostic codes](../../docs/v0294-owner-key-misc.md) and
[native test procedure](../../handoff/HANDOFF-v0294.md).

### v0295 — checked extension register reads

The ET4000AX physical owner now checks CR32–CR37 and SR06–SR07
reads against the restored inventory, current selector and Misc.
Contradictions still invalidate the owner map. Native desktop and
DOS return remain pending. See [implementation notes](../../docs/v0295-owner-inventory-reads.md)
and [native test procedure](../../handoff/HANDOFF-v0295.md).

### v0296 — repeated compatibility control write

The ET4000AX owner checks supported same-value CR34 writes after
closing exposed pages. Refused CR34 requests can now report both
the requested and saved bytes. Native desktop and DOS return remain
pending. See [implementation notes](../../docs/v0296-owner-control-write.md)
and [native test procedure](../../handoff/HANDOFF-v0296.md).

### v0297 — observe CR31 within the current physical owner epoch

The selected ET4000AX backend records a checked owner read of CR31
and verifies subsequent reads and same-value writes. It adds no
startup probe or restore write. Native desktop and DOS handback
remain pending. See [implementation notes](../../docs/v0297-owner-cr31.md)
and [native test procedure](../../handoff/HANDOFF-v0297.md).

### v0298 — sequencer control writes

The ET4000AX owner verifies exact SR06 and SR07 repeats against
the saved inventory. Traced builds also report blocked standard
reset, clock and Misc requests. Native desktop and DOS handback
remain pending. See [diagnostics](../../docs/v0298-sequencer-controls.md)
and [native test procedure](../../handoff/HANDOFF-v0298.md).

### v0299 — physical CRTC control writes

The ET4000AX owner uses one lookup for the saved indexed register
inventory. It verifies exact repeats across CR32–CR37 and refuses
alternate read-modify-write mode at owner-map initialization.
Native desktop and DOS return remain pending. See
[implementation notes](../../docs/v0299-owner-crtc-controls.md) and
[native test procedure](../../handoff/HANDOFF-v0299.md).

### v0300 — scanout changes during Windows startup

The ET4000AX backend tracks verified changes to the display and cursor
start address bits and the high vertical scanout bits, and can replay
them during blanked context restore. The traced system-only VDD can
capture owner I/O, page refusal and shutdown results to a host file on
a dedicated emulator COM2. The latest native screenshot reports entry
restore and release after an aborted startup (red 42h). Desktop startup
and normal DOS return remain unverified. See the
[one-boot procedure](../../handoff/HANDOFF-v0300.md) and
[technical notes](../../docs/v0300-scanout-and-startup-trace.md).

### v0301 — sequencer reset during stock VGA startup

The native COM2 trace shows that page admission was blocked during
sequencer reset before the first unsupported CR3F write. PALVCTX
can reproduce the reset prefix in DOS and check banked VRAM, latches,
extension registers and palette access. The next run uses
[the DOS test procedure](../../handoff/HANDOFF-v0301.md). See
[the captured sequence and test scope](../../docs/v0301-reset-qualification.md).

### v0302 — corrected ET4000AX latch measurement

The v0301 DOS probe stopped before reset in both starting modes.
PALVCTX RESET now uses the existing banked mode-1 latch snapshot
and runs the full VRAM comparisons independently. See the
[one-command DOS test](../../handoff/HANDOFF-v0302.md) and
[native findings](../../docs/v0302-reset-latch-witness.md).

### v0303 — qualified owner reset and CR3F repeat

The v0302 native DOS run retained 1 MiB of VRAM and the four latch
bytes in both tested modes. The system-only VDD now verifies the
measured reset sequence with pages closed, checks the live pipeline
on release, and verifies the subsequent CR3F zero repeat. Follow the
[Windows test procedure](../../handoff/HANDOFF-v0303.md) and see the
[native measurements and qualification limits](../../docs/v0303-qualified-owner-reset.md).

### v0304 — extended attribute writes during display startup

The v0303 status card identifies an AC16 data OUT. The v0304 overlay
pairs an extended DOS qualification with the updated system-only VDD,
covering the observed AC16 and AC17 zero repeats and subsequent KEY sequence.
See the [test procedure](../../handoff/HANDOFF-v0304.md) and
[measurements and VDD behavior](../../docs/v0304-owner-attribute-repeats.md).

### v0305 — protected-mode display initialization

The system-only Win3.1 VDD now accepts the VGA display driver's address
notification. Native v0304 passed DOS qualification and reached the PM
interface during Windows startup. Follow the [v0305 desktop and exit
test](../../handoff/HANDOFF-v0305.md).

### v0306 — DOS handback after the first Enhanced-mode desktop

v0305 launched Program Manager and returned far enough to run DOS VER. The
VM subsequently rebooted. v0306 qualifies the observed text-mode reset in
the system-only VDD and adds a DOS measurement for this direction of travel.
See the [evidence](../../docs/v0306-desktop-and-text-return.md) and the
[native procedure](../../handoff/HANDOFF-v0306.md).

### v0307 — text attributes and font access during DOS handback

The native v0306 text reset completed. Windows then requested a font
page after writing the extended text attributes and selecting plane 2.
v0307 handles this sequence in the system-only AX backend. See the
[trace analysis](../../docs/v0307-text-attributes-and-font-access.md) and
[native test](../../handoff/HANDOFF-v0307.md).

### v0308 — B800 text-page refusal

The v0307 DOS font test passed. The pre-mouse screenshot records a later
B800 page refusal. See the [decoder](../../docs/v0308-b800-refusal.md) and
[Windows test](../../handoff/HANDOFF-v0308.md).

### v0309 — screen blanking during text handback

The v0308 register snapshot identified SR01 bit 5 as the sole mismatch
on a B800 text-page demand. v0309 handles that display state in the
qualified system-only text decoder. See the [evidence](../../docs/v0309-blanked-text-handback.md)
and the [native exit test](../../handoff/HANDOFF-v0309.md).

### v0310 — system-only native handback checkpoint

Two v0309 Enhanced sessions returned to responsive DOS, including one with
a group opened by mouse. See the [native results](../../docs/v0310-system-only-handback.md).

### v0311 — Windows 3.1 update notification contract

The VGA keyboard hook and virtual mouse driver request an early per-VM display change check. See the [caller contract](../../docs/v0311-check-update-soon.md) and [handoff](../../handoff/HANDOFF-v0311.md).

### v0312 — retail Check_Update_Soon comparison

The supplied Windows 3.1 executable confirms both input hooks and the deferred display check. See the [retail evidence](../../docs/v0312-retail-update-soon.md).

### v0313 — full-screen update hints

The system-only lab implements the full-screen return for Windows 3.1 Check_Update_Soon. See the [v0313 handoff](../../handoff/HANDOFF-v0313.md).

### v0314 — windowed DOS change-check scheduling

Repeated input hints share a per-VM deadline. Timeout and keyboard polling issue one change check. See the [qualification and build commands](../../handoff/HANDOFF-v0314.md).

## v0315 windowed DOS text updates

Deferred change checks now compare the private 80×25 text page against its last acknowledged frame. The [v0315 handoff](../../handoff/HANDOFF-v0315.md) gives the supported layout and build commands.

## v0316 Windows 3.1 display event test

The shared display-event transport can be tested in a real DOS window with PALDISP.386 and PALDISP.EXE. See the [build and VM instructions](../../handoff/HANDOFF-v0316.md).

## v0317 native DOS VM timeout

The v0316 DOS-window event received a matched shell acknowledgment. The [v0317 test](../../handoff/HANDOFF-v0317.md) places a five-millisecond VM execution timer before that delivery and reports both observations.

## v0318 DOS keyboard-status poll test

The v0317 DOS window displayed the timer and completion PASS. The [v0318 handoff](../../handoff/HANDOFF-v0318.md) gives the focused fourth-poll test and an explicit DOS report path.

## v0319 ordinary windowed display checks

The [v0319 handoff](../../handoff/HANDOFF-v0319.md) records the native fourth-poll pass and the shared session test for DOS screen changes without input.

## v0320 native VM timers for windowed updates

The resident session adapter binds ordinary and early deadlines to the Windows VM timer. The [v0320 handoff](../../handoff/HANDOFF-v0320.md) gives the two-file installation and a DOS-window test of concurrent deadlines.

## v0321 DOS guest video backing

The [v0321 handoff](../../handoff/HANDOFF-v0321.md) covers recovery after Windows fails to release a guest video allocation.

## v0322 private guest bindings

The [v0322 handoff](../../handoff/HANDOFF-v0322.md) covers resident VGA and ET4000AX guest preparation and timing refresh.

## v0323 DOS guest BIOS video data

The [v0323 handoff](../../handoff/HANDOFF-v0323.md) covers private page checks and verified video data initialization before guest publication.

## v0324 DOS guest BIOS page observation

[PALDISP /BDA](../../handoff/HANDOFF-v0324.md) checks guest and system page-zero mappings during initialization and at the DOS prompt.

## v0326 BIOS page comparison

[PALDISP /BDA](../../handoff/HANDOFF-v0326.md) records system, guest and current low page-zero mappings independently.

## v0327 locked system BIOS page

[PALDISP /BDA](../../handoff/HANDOFF-v0327.md) compares a locked system page reference with live guest and system mappings.

## v0328 BIOS instance switching

[Retail VMM and VDDVGA findings](../../handoff/HANDOFF-v0328.md) and the corresponding PALDISP /BDA observation.

## v0329 BIOS instance registration

[Device_Init registration and focused build](../../handoff/HANDOFF-v0329.md) for guest-capable Windows 3.1 sessions.

## v0330 Switched BIOS data

[Guest initialization and host checks](../../handoff/HANDOFF-v0330.md) for the two BIOS video ranges.

## v0331 DOS cursor isolation

[Two-window stock VGA observation](../../handoff/HANDOFF-v0331.md) using PALDISP /A and /B.

## v0332 DOS cursor at guest startup

[Observe a newly created DOS window](../../handoff/HANDOFF-v0332.md) with PALDISP /NEW. Reports reuse PALDISP.TXT.

## v0333 Second BIOS video range

[Observe the seven bytes at 0484h across DOS startup](../../handoff/HANDOFF-v0333.md) with PALDISP /NEW.

## v0334 Consolidated Windows 3.1 BIOS diagnostic

[Run PALDISP /ALL](../../handoff/HANDOFF-v0334.md) once to collect startup mappings, timer and display results, inactive VM metadata, four BIOS ranges and the cursor control in PALDISP.TXT.

## v0335 Resident guest BIOS safeguards

[Startup mapping, scheduler, roster and BIOS checks](../../handoff/HANDOFF-v0335.md) for guest-capable Windows 3.1 sessions. The selected lab platform remains system-only.

## v0336 Guest lifecycle

[Guest admission and teardown checks](../../handoff/HANDOFF-v0336.md) validate the VM roster before guest allocation and during lifecycle notifications.

## v0337 Windows 3.1 VM lifecycle observation

[Collect two guest lifetimes](../../handoff/HANDOFF-v0337.md) with one PALDISP /LIFE report.

## v0338 Windows 3.1 early resume

[Handle VM_Resume before critical initialization](../../handoff/HANDOFF-v0338.md) and replay the native lifetime sequence on both modeled boards.

## v0339 Private DOS guest lab

[Build the separate one-guest raw image](../../handoff/HANDOFF-v0339.md) and run its host integration check. The image cannot yet run DOS applications.

## v0340 Guarded private text access

[Exercise B800 byte reads and writes with a simulated VMM](../../handoff/HANDOFF-v0340.md). Native guest retirement remains disabled.

## v0341 Private guest Get_ModTime

[Check the last video write time with a simulated system clock](../../handoff/HANDOFF-v0341.md). Native clock integration is pending.

## v0342 Private guest system clock

[Build the raw private guest with the resident VMM clock](../../handoff/HANDOFF-v0342.md). The system-only build excludes this wrapper.

## v0343 Controlled V86 page faults

[Collect four execution context samples in one isolated PALRET run](../../handoff/HANDOFF-v0343.md). The private guest driver remains link-only.

## v0344 Private guest V86 context checks

[Apply the v0343 observations to private guest fault checks](../../handoff/HANDOFF-v0344.md). The native lab remains link-only.

## v0345 Private text page transfer

[Round-trip the first 4 KiB of B800 through guest RAM](../../handoff/HANDOFF-v0345.md). Native mappings remain disabled.

## v0346 Private B800 RAM mapping

[Build the first private text-page mapping and test revocation](../../handoff/HANDOFF-v0346.md). Raw guest lab only.

## v0347 Native mapping diagnostic

[Run two isolated RAM mapping cycles and collect teardown in one Windows session](../../handoff/HANDOFF-v0347.md).

## v0348 Mapped display updates and teardown

[Exercise mapped text through display acknowledgment and two-stage teardown](../../handoff/HANDOFF-v0348.md). The guest image remains a raw link.

## v0349 DOS window text rendering

[Copy a frozen frame and render packed DIB rows](../../handoff/HANDOFF-v0349.md). Host coverage only.

## v0350 Win16 DOS text viewer

[Build PALGRAB.EXE and inspect the configured grabber](../../handoff/HANDOFF-v0350.md).

## v0351 Win16 viewer margins and blink repaint

[Recorded Windows 3.1 VGA grabber exports](../../docs/v0351-vga-grabber-exports.txt).

## v0352 Win16 grabber calling conventions

[Inspect NE exports and far returns on Linux](../../handoff/HANDOFF-v0352.md).

## v0353 Win16 callback viewer

[Build and verify the three viewer callbacks](../../handoff/HANDOFF-v0353.md).

## v0355 Windows 3.1 paint context

[Exercise the observed paint fields and scrolling](../../handoff/HANDOFF-v0355.md).

## v0356 Private DOS text transfer

[Query and read a frozen frame through the private PM lab](../../handoff/HANDOFF-v0356.md).

## v0357 DOS text frame receiver

[Read a complete frame and retain the last good image on failure](../../handoff/HANDOFF-v0357.md).

## v0358 Incremental DOS text transfer

[Reuse unchanged blocks from the previous frame](../../handoff/HANDOFF-v0358.md).

## v0359 Private grabber protocol negotiation

[Check the reader and VDD versions and reuse repeated screen data](../../handoff/HANDOFF-v0359.md).

## v0360 Win16 local register bridge

[Build the viewer and test the six-register transfer](../../handoff/HANDOFF-v0360.md).

## v0361 Standalone PM provider

[Check the private ID and transfer a synthetic frame from PALPM.386](../../handoff/HANDOFF-v0361.md).

## v0362 DOS text snapshot

[Pass a windowed DOS screen through PALPM to PALGRAB](../../handoff/HANDOFF-v0362.md).

## v0363 Refresh an open DOS viewer

[Verify successive snapshots without closing the viewer](../../handoff/HANDOFF-v0363.md).

## v0364 DOS viewer diagnostics

[Record both captures and viewer activation](../../handoff/HANDOFF-v0364.md).

## v0365 Live DOS test

[Run ten timed DOS updates with the existing PALPM provider](../../handoff/HANDOFF-v0365.md).

## v0366 DOS idle observation

[Watch a child command prompt with the existing PALPM provider](../../handoff/HANDOFF-v0366.md).

[v0367 Case-insensitive WATCH output](../../handoff/HANDOFF-v0367.md)

## v0368 BIOS keyboard polling

[Run the automatic direct text test](../../handoff/HANDOFF-v0368.md).

## v0369 Timer capture

[Check direct text writes without keyboard calls](../../handoff/HANDOFF-v0369.md).

## v0370 VxD text observation

[Run the PALPM VM timer experiment](../../handoff/HANDOFF-v0370.md).
