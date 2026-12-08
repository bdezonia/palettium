# v0197 — capture S3 engine mode before VDD reentry

## Native evidence

v0196 software Enhanced succeeds (four DOS round trips, zero errors).
With verified S3Accel=1 and RenderTrace=0, startup physical smoke passes
and user reports drawing works, pixel dragging feels somewhat faster,
but Alt+Enter DOS return corrupts the Windows screen. User can exit
blindly. Log: v0196-native-accel-DOS-return-PALLOG.TXT.
The engine really ran: 75,936 fills (0001:28A0), seven blits, 280
fallbacks, two rearms, no engine faults or interrupted commands.
Two restore calls/captures/replays report success, yet after *both*
returns every reported CRTC register reads FF, SR4 changes 0E to 04,
GR4 changes 00 to 04. Therefore software counters did not establish
that the packed framebuffer was still correctly mapped. The failure
is in the accelerated ownership/mode path, not proof of a bad ROP.
The active CRTC base and VGA miscellaneous output were not logged in
v0196; cannot yet identify whether address decode, VDD trapping, or a
different register state is responsible.

## Narrow correction

The observed OEM 0D capture includes CR40 when the registered state
flags bit 0 is set (VDD object 1:1F05 onwards; see v0190). v0196
initialized the engine *after* the initial private capture and
reconfigured it *after* the callback's recapture. Thus the recorded
mode could omit the engine gate that the driver subsequently needs.
That ordering is a concrete difference from the intended contract,
not proof that CR40 is the only cause of the native failure.

v0197 preserves the proven registration -> bank smoke -> 0D -> shadow
seed sequence. After successful acceleration smoke, normalize CR40 gate
and CR50 engine pitch, select bank zero and recapture mode. In the
private restore callback, establish the gate/pitch and bank zero
before 0D. This preparation uses only indexed CRTC access; no enhanced
command port calls or trace from the private restore callback. Continue
using synchronous task-side engine rearm before aperture output.

Verify packing/mapping (including miscellaneous-output CRTC selection,
engine gate and pitch when enabled) after rearm, after palette replay,
and after framebuffer replay. If layout is wrong, keep the shadow
authoritative, disable physical output and defer to a later safe
boundary/ownership event; never certify a replay merely because the
software write loop returned. New diagnostics expose MISC, cached
CRTC port, CR40, CR50, engine capture count, and post-engine layout
errors. No new flags, unknown VDD API, renderer fork or ET4000 changes.
Software S3 path retains the proven ordering.

This is a targeted correction and diagnostic, not a native proof of
the root cause. Do not additionally enable OEM engine-save flags or
speculate about timing. If it fails, restore S3Accel=0 and use the
new state observations to decide whether a matched VDD or explicit
direct-access protocol is needed.

## Validation and next test

Full host suite 236 PASS reports; S3 ASan/UBSan and 15 bridge lifecycle
scenarios pass. Verify engine gate/pitch and bank zero before capture
without enhanced-port traffic, test false-success replay regression:
mapping changes during rearm and after the final physical replay
chunk, both refuse online publication. Host models cannot establish
OEM VDD trapping or real hardware timing.

Apply v0197 over v0196. Build:
    sh tools/build-palwin31-complete.sh ~/Downloads/vga.drv S3T64
Copy PS3T6431.DRV to active Windows SYSTEM directory. Keep current
working SYSTEM.INI including S3Accel=1 and RenderTrace=0. Delete old
PALLOG.TXT from DOS. Start Windows Enhanced. Check initial desktop,
Alt+Enter windowed -> full-screen -> windowed DOS, and DIR/EXIT.
Inspect before repaint, then try drawing. Exit if safe; send log.
No map, no Standard or ET4000 repeat. If startup/return fails, use
S3Accel=0 or restore prior VM snapshot.

Performance: windowed DOS DIR slower than full-screen DOS; drawing
dragging subjectively slightly faster with acceleration. Keep as
backlog; no claim of bare-metal speedup from 86Box. After correct
accelerated switching, discuss original .RES, VDD/grabber and install.
