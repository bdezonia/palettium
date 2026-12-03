# v0134 — explicit native 800x600x256 candidate

## Scope and decision

v0133 is the native fallback. Start capability expansion with a resolution
change, not a new color encoding: Tseng native BIOS mode 30h is documented
as 800x600, 256 colors, one pixel per byte, A000 aperture and 480000 visible
bytes. Source: Tseng Labs, *ET4000 Graphics Controller Data Book* (1990),
"Mode 30", https://manuals.plus/m/db23f00af4e83256d746dbcb9869926ed1e4e0dbde40e21a9b338e43038f9304 .
512 KiB suffices for the visible image; it spans eight 64 KiB banks, with
44288 bytes beyond the image in the eighth bank. This is a documented
candidate, not evidence that a particular ROM or emulator implements it.
No VESA or new RAMDAC assumptions. 800 bytes is the expected packed pitch;
register and visual evidence must corroborate it.

## Live capability boundary audit

| Boundary | Current behavior / next action |
|---|---|
| `et4k_mode_info`, `et4k_mode_eligible`, `et4k_preferred_mode` | Add explicit 30h candidate, mandatory positive platform query and minimum VRAM; never auto-select it. Existing 2Eh/2Fh behavior unchanged. |
| `ET4K_Port.set_mode`, `pal_et4k_win16.c` | Geometry-only callback currently appropriate for INDEX8; Win16 provider refuses other geometries and has no query hook. Future explicit mode/format selection must convey actual layout without guessing. |
| `pal_et4k_session.c`, `pal_vdd.c`, `pal_enable.c` | Live plan chooses 640x400/480; native Enhanced runtime gates require known geometry, VRAM and OEM VDD. Do not relax merely because DOS works. Prove VDD bank/context ownership, DOS return, repaint and restore. |
| `pal_gdiinfo.c`, `pal_pdevice.c`, `pal_screen_host.c` | Geometry already passed through many paths; 1 plane, 8 bpp, palette policy hard-coded. Audit actual versus requested geometry and stride, cursor bounds, GDIINFO/Enable coherence, donor resources/grabber behavior before advertising another mode. |
| `pal_bitmap.c`, `pal_bitmap_device.c`, `palddi.c` | One-plane 1/8bpp DDB validation/binding; color and DIB paths have matching assumptions. No change here. Later distinguish DDB storage from screen format and explicit color model; retain mono-mask semantics. |
| Shared `rgfx`, `rg_hardware`, `rg_color`, blit | Existing generalized storage and optional block hooks suffice for this candidate. Planar VGA is not packed INDEX4; direct color requires verified DAC and channel layout. Native semantic conversion integration is future work. |

No changed Win16 mode advertisement, DDI exports, memory layout, palette
policy, VDD ownership, IRQ code, renderer or compiler model. Only common
ET4000 catalog/eligibility logic and Win16 boot marker affect the native
build. Native segment size is not known until Watcom links it.

## First test: DOS, not Windows

Build from repo root: `sh dos/build-et4k.sh`. Copy `build/dos/ET4KTEST.EXE`
to a disposable 86Box ET4000AX VM. Boot plain DOS in BIOS mode 03h (not a
DOS box under Windows). Use known configured VRAM, e.g. `ET4KTEST 512 800`.
Only `512 800` or `1024 800` opt into the experiment; 256 is refused.
Existing `INFO`, `256`, `512`, `1024` behavior is retained. Do not supply
capacity larger than actual. The explicit DOS query authorizes a trial,
not a non-destructive detection of board support.

The provider requests BIOS 30h, requires AH=0Fh readback 30h and checks
SEQ04 chain-4, GC05 256-color shift, GC06 A000 64K mapping before aperture
writes. These are conservative acceptance checks; if they fail, collect
reported raw values rather than bypass the gate. CRTC13/14/17 are logged
for pitch/addressing analysis, not sufficient alone to establish actual
pitch. The test writes address-dependent bytes to the whole visible
range before reading any back; verifies all 480000 bytes, including bank
signatures. No writing beyond the candidate image. Then it shows the
legacy gradient, two diagonals, four edge lines and center crosshair.
Check full screen fills correctly, no wrapped rows, black strips, repeated
banks, skew or missing bottom/right border. Visual inspection is necessary:
VRAM readback alone cannot prove display scanout geometry or palette.
With v0135, press Q/q (not any key); copy ET4KTEST.TXT back. DOS text mode 03h restored and checked on success. On mode
failure the backend calls restore if a mode was attempted. Use a VM snapshot
in case of firmware/emulator failure. Send final console output, ROM version,
VRAM configuration and visual result (screenshot if useful).

## Windows regression

Build the normal complete driver, check KERNEL-only imports, exports,
resident segments and map. v0133 evidence: primary 63613 / 65536 bytes
(1923 free), secondary 8957 (56579 free), DGROUP 24434. New native size
unknown; if overflow, capture exact error; keep segmentation adapter-local.
Copy newly built PALWIN31.DRV and use unchanged v0133 SYSTEM.INI. Enhanced
only, ordinary Paint drawing and selection, text and shutdown smoke test.
Log should say PALETTIUM BUILD v0134 and BIOS mode 2Eh, not 30h. Send map
and fresh PALBOOT.TXT. If log stale, first verify copied binary/log.

## Next milestones

After DOS evidence, plan opt-in 800x600 Win16 activation with a separate
verified VDD gate; validate geometry, GDIINFO, cursor, display origin,
repaint, palette, DOS switching and shutdown before general advertisement.
Then a real additional depth (planar indexed or direct-color depending on
verified hardware), DDB/DDI/color-model adaptation, second chipset and OS
adapters. No implied support for all board/RAMDAC configurations.

Preserve the performance backlog in HANDOFF-v0133.md: MS VGA and Palettium
neither maintain a dashed outline; actual dragged pixels on MS VGA track
the cursor rapidly, Palettium lags but is usable. No fake outline fix.
Return to portable block/mask kernels with controlled identical VM, image,
selection sizes and workload timing, not only storage callback counts.
