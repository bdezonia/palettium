# v0143 — planar hardware lifecycle binding

## Native evidence received

v0142 PALPLAN 512 PALETTE screenshot and corrected current report:
handoff/evidence/v0142-PALPLAN.TXT and v0142-palette-chart.png.
The earlier attached report was stale v0137; the user then supplied
the genuine v0142 file (do not count stale file as a v0142 test).
BIOS 12h, planar SEQ04=06 GC05=00 GC06=05 CRTC13=28 14=00 17=E3.
AC10=01 AC12=0F AC14=00 DACMASK=FF; identity entries 00..0F, all
48 DAC components, all 16 BIOS centers, palette unchanged afterward,
BIOS restored=03, exit 0. 640x480 screenshot has expected central
256x192 chart; sampled RGB centers correspond to the programmed
6-bit values expanded in 86Box (0,129,194,255). No real-card timing.

## Reusable backend

New `hardware/vga_planar/vga_planar_hw.[ch]` composes the existing
four-plane storage bridge and verified generic attribute/DAC setup
inside the existing `RG_Hardware` interface. No changes to the shared
renderer, hardware interface, ET4000 packed backend, or live DDI.
The backend is applicable to VGA-compatible chipsets with a verified
mode-12 implementation, not a detector. The DOS and native Windows
platforms must supply their own BIOS, port and aperture adapters.

- Accept known installed VRAM >=256 KiB and complete I/O + restore
  callbacks, exact 640x480 INDEX4 request only. Refuse other modes
  without touching hardware. This is not a card identity/capacity
  probe, and does not establish arbitrary higher-resolution support.
- Platform callback must establish and confirm BIOS 12h under exclusive
  ownership; mark attempt before calling it. Verify organization as
  in v0137, configure GC enable set/reset=0, rotate/replace=0, bit
  mask=FF, read back these three registers, then program/verify the
  v0142 fixed palette. No aperture access until resulting mode valid.
- Prepare the unchanged planar4 translation and report logical
  pitch=320 bytes, capacity=153600. The physical pitch is 80 per plane
  with 38400 addresses per plane, not a banked 4bpp linear aperture.
  Expose byte hooks through RG_Hardware; plane selection stays in
  hardware backend. No new acceleration or block claim. Existing
  pal_planar4_bind also uses the extracted reusable prepare/byte hooks.
- No set_palette hook: fixed16 cannot be changed through dynamic
  palette APIs. No acceleration hook. Software fallback remains.
- Failure after any mode attempt invokes restore through rg_hw_open
  rollback; no mode attempts for invalid inputs. rg_hw_close erases
  the binding, invalidates backend access before platform restore,
  repeated close is harmless; reopen is allowed. Never reinitialize
  a live backend, never bypass rg_hw_open/close.

The provided RG_Hardware backend itself is host-staged, NOT linked into
PALWIN31 or the DOS probe yet. The native primitives were tested separately
in v0137/v0142. Simulated end-to-end tests use independent DOS register
and aperture model, raw plane bytes including last screen pixel;
verify refusal of wrong mode/capacity/missing restore, double open,
fixed palette gate and out-of-range access, successful rollback, stale
access guards and reopen. Seven injected failure paths (BIOS refusal,
layout, GC write, AC mode, AC palette, DAC component, mask) restore
once without any framebuffer access. Actual Watcom native backend
link/runtime remains pending. Build marker only native change, so no
routine Windows repeat or map check until native sources are linked.

## Next

Prepare private PDEVICE and screen host admission/publication for
PLANAR16 (separate fixed color model, 4bpp logical stride and
explicit memory/screen target dispatch), while byte-identical live
INDEX8 route remains. Bring DRAWMODE/physical objects, mono
conversion, cursor and DIBs into staged host integration, then
native Win16 mode/platform ownership with stock VGA VDD/grabber
assessment and segment-local cold code, explicit opt-in mode,
map/import audit and Enhanced-only bringup. Do not advertise until
required paths exist and are verified. See handoff/HANDOFF-v0143.md.
