# Windows 3.1 adapter

This adapter connects Win16 GDI/DDI calls to the shared C89 renderer and
ET4000AX backend. See the [project README](../../README.md) for architecture
and host tests. Native drivers are experimental; use disposable 86Box VMs.

## Driver builds and current status

| Driver | Purpose | Runtime status |
| --- | --- | --- |
| PALSTAGE.DRV | Non-activating staging and ABI checks | Never install |
| PALTRIAL.DRV | Standard-mode trial | Desktop validated |
| PALX386.DRV | Enhanced-mode startup only | Desktop validated |
| PALXHOOK.DRV | Enhanced-mode INT 2Fh observer and experimental recovery | One full-screen DOS round trip and clean shutdown with PALWATCH /repaintonce validated |
| PALXRPT.DRV | Driver-managed USER repaint | Native full-screen and repeated full-screen/windowed switching and clean shutdown validated |
| PET4K31.DRV | Combined Standard/Enhanced activation build (formerly PALWIN31.DRV) | v0149 Enhanced runtime reported good; new filename smoke pending. See [current handoff](../../handoff/HANDOFF-v0150.md). |

The tested full-screen/windowed transitions and repaint work on the OEM
reference configuration. Arbitrary mid-draw switching, broader DOS programs,
active video ownership and independent VDD/grabber support remain unvalidated.
Assisted save/restore is not enabled.

## Build from the repository root

Configure Open Watcom (including `wcc`, `wcc386`, `wcl`,
`wlink`, `wasm`, `wrc` and `wdump`). For a complete
host/native validation, run `make check-all` from the project root;
for only native compilation/linking, `make native-all`.
`make native-list` previews all jobs. See the
[master native build](../../docs/v0240-native-master-build.md).
All historical driver and diagnostic variants built by the master
remain opt-in, not install instructions.

For individual builds:

```sh
make -f makefiles/Makefile test-all
sh windows/win31/build-palddi.sh
sh windows/win31/build-paltrial.sh
sh windows/win31/build-palx386.sh
sh windows/win31/build-palxhook.sh
sh windows/win31/build-palwatch.sh # optional live diagnostics
sh windows/win31/build-palxrpt.sh # validated Enhanced baseline
sh windows/win31/build-palwin31.sh # combined PET4K31.DRV
```

Build only the variant needed for a given experiment. Products go in
`tests/exes/`. The older activation builds default to tracing; PALTRIAL alone supports
`PAL_TRIAL_TRACE=0` for an untraced build.
PET4K31 defaults to quiet rendering (`RenderTrace=0`) while retaining
startup, shutdown, notification changes and bounded failures. Set
`RenderTrace=1` for verbose drawing diagnostics. See
[performance isolation](../../docs/v0087-calc-trace.md) and
[shutdown drawing/cursor counts](../../docs/v0088-cursor-profile.md).
For the resolved Enhanced window-control hang, see [v0097 baseline](../../docs/v0097-baseline.md).
Enable detailed tracing only when needed; it can change timing. Native driver link audits
check expected exports, module name, KERNEL-only imports, resident
segments and the code reserve for every build.

## Independent VxD experiment (v0202)

`sh windows/win31/vxd/build-probe.sh` builds the optional non-display
loader probe into `build/vxd/PALPROBE.386`. No display driver rebuild,
VDD replacement or donor resources needed. See [test and rollback](../../docs/v0202-vxd-probe.md).
Native linking and startup are pending.

## Original startup resources (default since v0201)

Build and bind the independent shared resources without VGA.DRV:

```sh
sh tools/build-palwin31-complete.sh ET4K
```

The S3 target is `S3T64`. Preserve the prior OEM VDD/grabber and
known working INI, with Enhanced acceleration disabled. The original resource set passed S3 Enhanced native testing;
ET4000 native confirmation remains pending. See
[v0200 native test plan](../../docs/v0200-original-resources.md).

## Bind local startup resources (legacy control)

The legacy control builds use locally supplied VGA.DRV resources.
For example, to prepare PALXHOOK (adjust the local VGA.DRV path):

```sh
python3 tools/win31_trial_resources.py ~/Downloads/vga.drv --extract tests/exes/PALBOOT.res
wrc -q -bt=windows tests/exes/PALBOOT.res tests/exes/PALXHOOK.DRV
python3 tools/win31_trial_resources.py ~/Downloads/vga.drv --verify tests/exes/PALXHOOK.DRV
python3 tools/check_win31_imports.py tests/exes/PALXHOOK.DRV
python3 tools/check_win31_resident.py tests/exes/PALXHOOK.DRV
```

For PALTRIAL/PALX386 use the corresponding filename.
Do not install if a required audit fails.
Proprietary resources and OEM VDD/grabber binaries are not distributed here.

## Standard-mode trial

Use an ET4000AX VM with 256 or 512 KiB VRAM, matching the configured value.
Back up SYSTEM.INI and save a VM snapshot. Keep the working VGA configuration
and copy the resource-bound PALTRIAL.DRV into `C:\WINDOWS\SYSTEM`. Change
only the indicated keys in the existing sections:

```ini
[boot]
display.drv=PALTRIAL.DRV

[Palettium]
VRAMKiB=512
TrialEnable=4401
```

Set VRAMKiB to 256 instead on a 256 KiB VM. Start `WIN /S`.

## Enhanced-mode observer trial

Use the validated 512 KiB ET4000AX OEM configuration (VGA448.DRV reference
installation), not the stock VGA VDD. Preserve other INI entries and take
a snapshot before changing drivers. Copy the resource-bound PALXHOOK.DRV
into SYSTEM, then set the following keys in the existing sections:

```ini
[boot]
display.drv=PALXHOOK.DRV
286grabber=VGACOLRX.GR2
386grabber=V7VGA.3GR

[386Enh]
display=VDDTLI4.386

[Palettium]
VRAMKiB=512
EnhancedStartup=4402
EnhancedHook=4403
```

Start `WIN /B` on the current VM (confirm Enhanced mode). For the startup-only fallback use PALX386.DRV instead;
it does not install the hook. Do not enable assisted save/restore.
The observer receives background/foreground notifications. Bank/cursor
resynchronization plus `PALWATCH.EXE /repaintonce` restored the desktop and
allowed normal shutdown in a VM test. The earlier visible-monitor hang is
not isolated. See [repaint and shutdown experiment](../../docs/v0082-repaint-shutdown.md).
For the validated PALXRPT native repaint configuration, follow
[the v0083 instructions](../../docs/v0083-native-repaint.md); no PALWATCH
process is needed. Retain PALXRPT and PALTRIAL as the validated single-mode
baselines. For PET4K31, see [current naming and install instructions](../../docs/v0150-driver-names.md)
and [historical combined build](../../docs/v0085-unified-win31.md).
On a hang or hook-removal conflict, recover the logs before restoring the VM
snapshot. Never attempt live unloading of the observer. Save `C:\PALLOG.TXT`
and `C:\PALWATCH.TXT` before the next launch overwrites them; also save
BOOTLOG.TXT if relevant.

## Further reading

- [Enhanced-mode VDD research](../../docs/v0075-enhanced-mode.md)
- [Enhanced startup design](../../docs/v0076-enhanced-startup.md)
- [Notification observer design and limitations](../../docs/v0078-notification-observer.md)
- [Patch notes](../../patch-notes/)
- [Historical README archive](../../docs/history/win31-readme-through-v0078.md)

Keep this guide current rather than appending milestone history.

### Application compatibility

The memory DDB adapter supports single-segment and conventional row-segmented
1/8bpp huge bitmaps. v0099 advertises RC_BITMAP64; native Paint large
canvas support passed in both Windows modes. See
[large bitmap support](../../docs/v0099-huge-bitmaps.md). v0100 captures
bounded cursor shape history at shutdown to diagnose the missing Paint
drawing cursor. See [cursor history](../../docs/v0100-paint-cursor.md).
v0101 adds bounded small memory bitmap tracing (optional `MaskTrace=1`,
now off by default). Keep `RenderTrace=0`. See
[mask trace](../../docs/v0101-mask-trace.md). v0102 corrects the
monochrome pen/brush color conversion used by Output and solid-pattern
BitBlt; Paint cursors confirmed working in both modes.
See [monochrome objects](../../docs/v0102-mono-objects.md).
v0103 introduced bounded `ControlTrace=1` for the missing control glyph
investigation; `ControlTrace=0` disables it. See
[control bitmap trace](../../docs/v0103-control-bitmaps.md).
v0104 adds [solid-brush ternary ROP3](../../docs/v0104-solid-rop3.md)
for all 256 truth tables on indexed 1/8bpp surfaces. Native radio/check glyphs
validated in Enhanced. v0105 turns ControlTrace off by default and enables
`SaveTrace=1` for [BMP export investigation](../../docs/v0105-dib-export.md).
Filled rectangles no longer hung in the reported Standard-mode test;
Enhanced colored geometric outlines and fills validated in v0108. Paint foreground text color validated in v0110; text failure 0004 remains open.
v0106 adds [huge raw DIB transfers](../../docs/v0106-huge-dib.md) with KERNEL range validation; DIB byte streams do not use DDB segment padding. Native export validated in Enhanced; import remains host-tested. v0107 incorporates the Watcom reserved-identifier correction (`is_huge`), disables SaveTrace by default, and enables `DrawColorTrace=1` for bounded distinct color-state records. See [drawing color diagnostics](../../docs/v0107-draw-colors.md).
Routine rendering VM validation uses Enhanced only; both modes for
mode-sensitive changes or stable milestone regression.
Shared rendering performance optimization remains planned, including very slow flood fill with repeated cursor blinking compared to VGA. Calculator rendering speed was accepted in v0089.
The Enhanced window-control hang stopped reproducing in v0096 with the
386 mailbox, including the full runtime configuration. Standard mode uses
the legacy mailbox and passed its regression. DOS applications are full-screen
only in Standard mode; Alt+Enter window toggling is Enhanced-only.

The v0097 default configuration is documented in
[baseline and handoff](../../docs/v0097-baseline.md). Diagnostic switches
remain available but normally need not be specified. Keep all authorization
keys. If Standard startup reports `GATE BLOCKED` and `KEY=0000`, check
`TrialEnable=4401` before debugging framebuffer initialization.

[v0108](../../docs/v0108-insideframe.md) accepts PS_INSIDEFRAME (style 6) as a nominal solid one-pixel pen, retaining the requested color for GDI simulation. Native red/cyan width-two requests previously failed. DrawColorTrace stays enabled for confirmation; text handling is unchanged.

[v0109](../../docs/v0109-mono-text.md) honors independent physical black/white foreground and background for monochrome text; adds bounded logical DRAWMODE color tracing. v0108 native pen correction validated. Text color fix remains pending native validation.

[v0110](../../docs/v0110-pattern-brushes.md) adds owned 8x8 monochrome and INDEX8 bitmap-pattern brushes, tiled ROP3 and Output fills; native Paint text-color result PASS (red on black, matching VGA reference). The v0109 native log shows black/white logical mask text and rejected pattern brushes. For build plus resource binding and audits, run `sh tools/build-palwin31-complete.sh ~/Downloads/vga.drv` from the repository root.

[v0111](../../docs/v0111-pixel-dispatch.md) selects shared pixel-format dispatch per surface, preserving current native DDI layouts, mode support and INDEX8 row fast paths. Rebuild all native objects because internal RG_Surface/RG_Device layouts change. No new video modes or DDI bitmap depths are advertised.

[v0112](../../docs/v0112-full-width-rop.md) uses masked full-width physical pixel ROP2/ROP3 and supports solid-pattern transfers across all matching raw formats in the shared library. v0111 Enhanced startup/drawing/shutdown smoke test logged successfully (20261201-230453); no new native DDI depths or video modes. Existing 1/8bpp conversions and tile storage retain their current scope.

[v0113](../../docs/v0113-full-width-objects.md) widens private pen/brush color fields to exact 32 bits and generalizes shared solid/hatch geometry to all ten raw formats. Win16 still realizes indexed palette objects; GDI receives updated private size queries (12-byte pen, 84-byte brush). Rebuild all native objects. v0112 Enhanced runtime smoke test passed per user; Paint spray tool draws nothing on black (white foreground), deferred until generalization is complete.

[v0114](../../docs/v0114-full-width-tiles.md) extends owned bitmap-pattern tiles to all ten raw formats and generalizes same-format tiled ROP3 and patterned geometry. Private brush size is now 276 bytes; Win16 still accepts only 1/8bpp bitmap patterns and resolves monochrome colors as before. v0113 Enhanced smoke test passed per user (PALBOOT 20261201-232958). Rebuild all native objects.

[v0115](../../docs/v0115-full-width-text.md) generalizes shared text foreground and background to all ten raw pixel formats without changing the Win16 DDI or font decoding. Rebuild all native objects after the internal C signature change. v0114 Enhanced smoke test passed per user (PALBOOT 20261201-234046); v0115 host regression passes, native validation pending.

[v0116](../../docs/v0116-full-width-cursor.md) generalizes shared monochrome AND/XOR cursor composition to all ten raw formats using the surface mask. Saved-under already uses full-width pixels; no cursor state layout or native DDI changes. v0115 Enhanced smoke test passed per user (PALBOOT 20261201-234840); v0116 host regressions and Enhanced cursor smoke test pass (PALBOOT 20261201-235755).

[v0117](../../docs/v0117-color-models.md) adds a standalone portable color interpretation module and host tests. The Win16 build does not yet link or invoke the module: raw palette indices, monochrome expansion and background-match behavior are unchanged. No native retest is required for this host-only checkpoint. Converted transfers are next.

[v0118](../../docs/v0118-color-blit.md) integrates explicit source color translation into shared tiled ROP3 traversal and exposes solid/tiled semantic transfers for all ten formats. The Win16 adapter still calls the existing raw/mono transfer interfaces; no new native depths are advertised. v0117 scalar conversion tests passed on user host. Rebuild and smoke-test native patterned text because the shared tile loop changed.

[v0119](../../docs/v0119-format-audit.md) completes the scoped shared-renderer depth audit and extends mono-mask transfers to every supported packed/raw format while consolidating the general ROP3 traversal. v0118 passed user runtime. Native Win16 remains 1/8bpp DDBs and 8bpp screen; native direct-color mode/bitmap negotiation and planar storage are not implemented. v0119 passed the user Enhanced smoke test (PALBOOT 20261202-003135).


[v0120](../../docs/v0120-pixel-scanlr.md) implements Pixel and ScanLR for validated 1/8bpp memory bitmaps, including huge selectors, using common full-width physical pixel operations. Screen scan cursor exclusion is row-interval-specific. Optional `PixelTrace=1` samples point reads/writes and scans; per-operation/target shutdown counters are always available in trace builds. Host tests pass; native Enhanced drawing and faster flood fill confirmed, spray still fails and no Pixel writes reached the driver.

[v0121](../../docs/v0121-scanline-capability.md) adds the mandatory PC_SCANLINE capability and optional PALPIX.EXE public GDI diagnostic. Native validation pending.

[v0122](../../docs/v0122-operation-trace.md) adds opt-in `OpTrace=1` for aggregate BitBlt, Output and DeviceBitmapBits geometry/return counts. v0121 native point dispatch and physical readback validated; spray still under investigation.

[v0123](../../docs/v0123-code-segments.md) moves diagnostic code into `PALDIAG_TEXT` with explicit far boundaries; native link and A/B operation trace sessions validated.

[v0124](../../docs/v0124-mono-brush-dither.md) retains logical RGB solid-brush intent for ordered monochrome dithering, fixing a host-reproduced empty spray-mask sequence. Native spray and saved BMP pass; comparison to MS VGA shows comparable deterministic deposits. Routine tests use Enhanced mode.

[v0125](../../docs/v0125-code-segments.md) moves additional task-side diagnostics behind Win16-local far-call gateways; the linker map audit reports physical segment headroom. Native v0125 validated: 4090 primary bytes free. [v0126](../../docs/v0126-scan-text.md) optimizes ScanLR and removes the misleading zero-count text failure diagnostic; native v0126 log clean (2218 ScanLR calls), 4058 primary code bytes free. [v0127](../../docs/v0127-cursor-readthrough.md) uses the shared saved-under cursor for read-only horizontal searches, avoiding scan-induced hide/show cycles; native v0127 validated (10926 scans, user reports slightly faster fills and normal cursors, 3468 primary bytes free). [v0128](../../docs/v0128-text-row-dispatch.md) reduces default software glyph row-address and clipping overhead without changing DDI or hardware overrides; native v0128 text performance validated qualitatively (3576 text calls, 3118 primary code bytes free). [v0129](../../docs/v0129-byte-row-blits.md) specializes shared callback COPY and extends byte-row dispatch to 16/24/32-bit storage; native v0129 validated with noticeably improved window movement and usable page scrolling, but slow line scrolling and large Paint selection drags. [v0130](../../docs/v0130-huge-bitmap-window.md) caches each huge operand's logical segment range; no common renderer or hardware interface changes. Native v0130 link/runtime passed, drag not materially faster. [v0131](../../docs/v0131-block-storage.md) adds optional contiguous read/write hooks for Win16 DDBs and ET4000 VRAM; rebuild all objects, native link/runtime passed; lasso remains slow, rectangle may be slightly faster. [v0132](../../docs/v0132-mask-rows.md) optimizes shared packed fills and binary mono mask conversion; boot logs identify the build version. Native v0132 link overflowed; v0133 retains all rendering changes and resolves the overflow.

[v0133](../../docs/v0133-lifecycle-segments.md) moves cold startup and shutdown orchestration into `PALINIT_TEXT` in traced Win16 builds. Public DDI entry points, IRQ/repaint paths, shared rendering and existing near callbacks retain their placement and calling conventions. Native v0133 link and Enhanced runtime passed: build marker present, 1923 primary code bytes free, no point failures or cursor rejects/mismatches. Paint lasso drag/place usable but slower than Microsoft VGA. VGA also does not maintain a dashed outline during dragging; no outline defect established.


### v0134 capability-expansion candidate

See [v0134 native mode probe](../../docs/v0134-native-mode-probe.md). Windows still selects the existing 640-wide INDEX8 modes only; the 800x600 DOS candidate is not advertised or enabled here. The native build marker is v0134. Rebuild and audit the map; v0133 remains the native fallback (1923 primary bytes free). Enhanced smoke test only.

### v0135 diagnostic follow-up

Only the Windows build marker changes to v0135. No Win16 behavior changes; the native v0134 regression remains pending. The DOS probe now waits for Q and saves a report. See [v0135](../../docs/v0135-dos-test-capture.md).

### v0136 opt-in mode 30h

See [native Windows trial](../../docs/v0136-win31-mode800.md). Keep the existing 512 KiB Enhanced OEM configuration; add Experimental800=1 in [Palettium] to select 800x600x256. Missing/zero retains the existing default. Mode 30h has passed DOS, not yet Windows. Validate startup, desktop, corner cursor, drawing and shutdown before DOS switching.

### v0137 planar groundwork

v0136 800x600 Enhanced desktop verified; switching log records three successful foreground recoveries and repaint returns. Windows behavior is unchanged in v0137, except marker. DOS-only [planar probe](../../docs/v0137-planar4.md); no native Windows 16-color claim and no Windows repeat required for this patch.

### v0138 staged display format policy

The DOS v0137 planar probe passed. [v0138](../../docs/v0138-display-format-policy.md) adds host-only fixed-16 GDI candidate and color model groundwork, not live activation or additional DDB support. Windows behavior unchanged apart from build marker. No native repeat needed.

### v0139 staged four-plane memory DDB

[Planar DDB provider](../../docs/v0139-planar-ddb.md) separates
initial small plane-sequential hypothesis (corrected in v0141) and
huge row-interleaved selector layouts from logical INDEX4 storage. Host-only candidate; not linked into the
native driver, no change to live 1/8-bit paths or supported modes.

### v0140 VGA.DRV reference diagnostic

Build `sh windows/win31/build-palvga.sh`, run PALVGA.EXE under Microsoft
VGA.DRV in Enhanced mode, and return C:\PALVGA.TXT.
See [probe procedure and evidence limits](../../docs/v0140-vga-reference-probe.md).
No PALWIN31.DRV rebuild or replacement required.

### v0141 reference reconciliation

User VGA.DRV report passed. [Reference analysis](../../docs/v0141-vga-reference-colors.md)
corrects staged small DDB addressing to row-interleaved and establishes
a candidate fixed16 palette and nibble PCOLOR contract. No changes
to live Win16 drawing; actual private DDI layout not yet proven.

### v0142 planar palette

[Generic VGA palette programmer](../../docs/v0142-planar-palette.md)
and shared fixed16 profile are being tested in DOS first. Neither is
linked into PALWIN31.DRV; no new native capabilities and no rebuild
required for this patch.

### v0143 planar hardware lifecycle

Native DOS palette verified; [RG_Hardware planar backend](../../docs/v0143-planar-hardware.md)
is host-staged, pending Win16 screen/PDEVICE integration. No native
behavior or native map change except marker.

### v0144 planar screen admission

[Staged planar host](../../docs/v0144-planar-screen.md) uses the existing
20-byte PDEVICE ABI with logical bpp=4 and pitch=320, valid only via the
new isolated validator. Transactional publication, ColorInfo, Pixel
and ScanLR host-tested. No new native link or advertised capabilities.

### v0145 staged planar targets

[Target routing](../../docs/v0145-planar-targets.md) ties the staged
screen and candidate planar/mono memory DDBs to shared raster operations.
Host only, no native mode advertisement or changes to live INDEX8.

### v0146 staged planar objects and Output

[Physical objects](../../docs/v0146-planar-objects.md) and DRAWMODE extend
the staged target adapter to geometry and patterned transfers. Native
RealizeObject/Output and mode advertisement remain unchanged.

### v0147 DDI consolidation

[Generic DDI objects/targets](../../docs/v0147-ddi-consolidation.md) replace
the staged planar-only drawing pipeline. Native tile and dither share
the same mechanisms; native full dispatch migration remains next.

### v0148 native shared object realization

[Native RealizeObject](../../docs/v0148-native-object-realization.md)
now calls the same realization mechanism as the staged DDI adapter.
Native FAR capture, cached object layout and mode advertisement remain
unchanged. v0147 Enhanced native smoke passed; v0148 native link/map
and smoke pending.

### v0149 scalable Win16 code segments

[Large-code model](../../docs/v0149-win16-scalable-code.md) replaces
compact-model manual code relocation. All display-driver objects use
-ml; WLINK PACKCODE=48k and FARCALLS. Build fails if any code segment
has less than 8 KiB reserve in the map or NE binary. Shared source,
wire layouts, DDI ABI and fixed/preload residency preserved. Native
Watcom link and Enhanced smoke pending.

### v0150 canonical driver/log filenames

[Current naming and installation](../../docs/v0150-driver-names.md):
PET4K31.DRV, PET4K31.map and C:\PALLOG.TXT. Existing complete-build
script still works; edit display.drv only and retain working fallback.
