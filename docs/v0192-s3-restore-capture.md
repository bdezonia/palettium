# v0192 — repair the S3 VDD mode-reentry contract

## Native baseline and failure

v0191 successfully booted the S3 Trio64 Enhanced desktop, drew
normally and shut down. The subsequent full-screen DOS prompt
round trip returned to a 640x480 picture with recognizable Program
Manager geometry/colors but extensive vertical and horizontal
striping and displaced/corrupt image regions. Windows could still
exit normally. Evidence: v0191-native-DOS-return-PALLOG.TXT and
v0191-native-DOS-return.png under handoff/evidence. The actual S3
v0191 log confirms registration, capture, bank smoke and one
private VDD mode-restore callback, zero reported errors, and
normal hook removal/BIOS mode 03h restore. That prior callback
success checked BIOS/geometry/palette only, not the final image.

## Corrections grounded in the observed OEM interface

Further examination of the supplied exact OEM pair (fingerprints
in v0190-s3-oem-contract.md) identifies two differences.
The OEM DRV private restore entry (NE seg 1:a9a7 onward) resets
its bank tracking to zero, sets its mode and restores required
registers. The final operation before its far return
(seg 1:ab9d–abac) calls VDD private service 0Dh. The VDD 0Dh
routine (LE object 1:36b5–36f7) temporarily selects system VM
capture context, clears its capture-inhibit flag and captures
live VGA and extension registers before restoring its context.
The OEM reinitializes using VBE; Palettium instead keeps the
validated native BIOS 69h/E9h route, without VESA.

- Palettium v0191 returned to the VDD with the previous CPU bank
  selected. v0192 leaves the physical aperture at canonical
  bank zero after mode reentry and invalidates its software bank
  cache. Subsequent rendering selects the required bank normally.
- After successful private callback reentry and replay of the GDI
  palette, issue 0Dh again before returning to the VDD, as the OEM
  callback does. Skip recapture if registration has not completed
  or a capture is already in progress; guard against nested
  callbacks. Record the number of completed recapture calls,
  not a fabricated hardware success status.
- Temporarily borrowing video hardware (4005h/4006h) now suppresses
  timer cursor aperture access, in addition to foreground/background
  ownership (4001h/4002h) and the private callback itself. Invalidate
  the cached bank at both ends of each transition. No file I/O from
  the resident hook or callback. DDK describes 4005/6 as temporary
  video-register borrowing: https://dos-help.soulsphere.org/ddag31qh.hlp/winint2fabout.html

These changes align the software route with the observed lifecycle,
not the OEM engine or linear framebuffer machinery. No new VESA
call, no shared drawing code change, no Enhanced acceleration.
The precise cause of the visual corruption is unproven: VDD
register/mapping mismatch and incorrectly preserved video memory
remain distinct possibilities.

## Diagnostics

Record live mode register snapshots after initial capture, at the first
ordinary DDI after an ownership/reentry event (under the idle cursor
guard), and on shutdown after cursor unbind. Preserve index selectors;
no CRTC/SEQ/GC data writes or aperture reads/writes. Log raw CRTC
start/stride, packing/bank/aperture fields and VGA plane/write modes.
Record hook BG/FG/SAVE/RESTORE/FOCUS counters, callback and recapture
counts. A snapshot is not a coherent VMM trace nor proof of pixel
contents. If corruption persists and mapping matches, investigate
VDD memory save/restore rather than random register modifications.

## Verification and one next test

Strict host C89 suite and S3 ASan/UBSan validate mode reentry leaving
bank zero even when last render used a nonzero bank, full GDI palette
replay, no aperture accesses, read-only live snapshots preserving
the register indices/cache, 0Dh recapture and nested-call guard,
VDD temporary loan gating, trace one-shot behavior and failure
rollback. Native Watcom and VM round trip remain to be tested.

Apply v0192 over v0191. Build:
    sh tools/build-palwin31-complete.sh ~/Downloads/vga.drv S3T64
Install tests/exes/PS3T6431.DRV; retain the working SYSTEM.INI,
S3Accel=0 and RenderTrace=1; remove the old PALLOG.TXT.
WIN /3, confirm desktop works, open full-screen MS-DOS Prompt,
DIR, EXIT. Check whether desktop returns correctly, and whether
repainting (move a window after return) repairs corruption if any.
Exit Windows if safe and send PALLOG.TXT. No Standard repeat,
no map file, no second config. Do not enable S3Accel yet.
