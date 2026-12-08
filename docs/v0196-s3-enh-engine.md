# v0196 — S3 Enhanced hardware engine trial

## Baseline and scope

Native v0195 software Enhanced passed five full-screen DOS round trips.
PALLOG confirms five mode callbacks, five captures, five screen replays,
zero restore errors, zero cursor/layout waits and zero replay retries.
The user accepts the noticeable startup delay.
v0185 Standard and v0179 DOS acceleration are already native-validated.

Keep S3Accel=0 as the default. S3Accel=1 is now permitted for the exact
previously validated Trio64 4 MiB OEM Enhanced profile. No VESA, new
modes, resource, VDD assembly or ET4000 changes.

## Engine and backing

The existing S3 synchronous fill and screen-to-screen binary ROP
BitBlt overrides are reused. They update a RAM-only RG_Device view
of the existing authoritative shadow with the common software kernel,
then issue the corresponding hardware operation. No second framebuffer,
VRAM readback or duplicated raster algorithm. Ordinary software draws
continue to write through in foreground and update RAM while suspended.
Cross-surface and clipped cases retain software dispatch. The startup
reversible fill/copy/XOR smoke checks both RAM and independent physical
aperture contents, not merely the logical shadow.

On background/temporary video loan, disable engine dispatch and advance
an ownership epoch. Register setup and idle polling stop on stale epoch;
an already issued command cannot be undone, so the RAM operation is not
reapplied. At a safe foreground task boundary, validate layout,
reconfigure the engine and wait idle, then replay palette and RAM
framebuffer. Resume overrides with cumulative counts intact. No reliance
on OEM engine-state save/restore flags or new undocumented VDD calls.
A hardware timeout keeps the faulted aperture quarantined. An epoch
check cannot make an individual port access atomic with a native VDD
notification; host tests are not proof of native I/O timing or trapping.

## Host validation

Full suite 236 PASS reports; S3 ASan/UBSan passed. Includes 13 bridge
lifecycle scenarios, all 16 engine ROPs, physical vs shadow comparison,
wrong-engine smoke refusal, DOS overwrite, background drawing, rearm,
interruption during setup and after command submission, and replay of
the XOR result exactly once. No extra aperture traffic from accelerated
visible operations after startup. Native Enhanced engine activation and
switching remain experimental; real speedup is not established.

## Native test (one build)

Apply v0196 over v0195.
    sh tools/build-palwin31-complete.sh ~/Downloads/vga.drv S3T64
Install the resulting PS3T6431.DRV in the VM. Keep working SYSTEM.INI
and exact OEM VDD/grabber pair. Change only S3Accel=1 in [Palettium].
Boot Enhanced, check desktop and cursor, move/resize windows, draw
large filled rectangles and drag selections in Paintbrush. Full-screen
DOS DIR/EXIT, inspect before moving windows, repeat drawing and drag;
repeat round trip once or twice. Exit Windows and send PALLOG.TXT.
Look for ENGINE INIT OK, ENGINE SMOKE OK, nonzero fills/blits beyond
startup, engine rearms and zero faults/rearm errors. Snapshot workload
counts permit comparing actual engine usage before/after DOS.
If failure, recover from DOS with S3Accel=0 (or restore v0195 snapshot).
No routine map or ET4000/Standard test required for this trial.
The Win16 build runs native segment-capacity and NE checks as usual.
Test in the VM, not valuable bare hardware.

## Next phase

After native acceleration result, consolidate a new-chat full snapshot
and discuss self-contained original resources (.RES), the OEM VDD and
grabber dependencies, and a simpler install/configuration workflow.
Keep proven software/accelerated paths available; investigate and
replace dependencies with isolated tests rather than replacing several
pieces simultaneously. ET4000 regression at shared release milestone.
