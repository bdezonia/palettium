# v0191 — S3 Enhanced resident VDD bridge

## Why this is the next integrated candidate

v0188/0189 successfully returned from Enable on the logging configuration,
but Enhanced Windows never reached the desktop. Both cursor-mailbox choices
failed; the exact OEM INI boots with the OEM driver, but fails without usable
logs with Palettium. v0190 establishes the missing private VDD registration
contract and adds the OEM-compatible legacy banking route. It is not a proven
root cause. v0191 connects the complete startup lifecycle and callback to
the native driver rather than testing another isolated prerequisite.

## Interface and architecture

The examined OEM pair is VDDS3764.386 / S3911GRB.3GR. The driver
requests assisted save/restore (INT 2Fh AX=4000h, style 1), obtains the
VDD protected-mode API through 1684h/BX=000Ah, and registers resident
state and a far mode-reinitialization callback with service 0Ah.
Service 0Dh captures the working register state. The VDD retains
pointers beyond the registration call; merely detecting a live selector
is insufficient. See v0190-s3-oem-contract.md for the static analysis.

Palettium uses its own C89 lifecycle adapter and small USE16/.386
assembly ABI boundary. Full 32-bit register halves, flags and segment
registers are preserved across the interface and callback. The resident
three-word state, 14 selector words, flags, idle engine status and
callback remain in fixed/preloaded driver segments. The extended-register
capture flag is set; acceleration and linear-framebuffer flags are
not. There are no registered fault-patching code selectors or linear
aperture selectors. The existing shared protected-mode INT 2Fh hook
handles background/foreground and save/restore notifications; ET4000's
hook behavior is unchanged.

Enhanced S3 sequence:
1. Validate exact profile, original Trio64 identity and capacity.
2. Resolve VDD API and VM ID, install notification hook, request assist.
3. Activate native BIOS mode 69h and shared screen/palette host.
4. Register private state and the mode callback (0Ah); check carry.
5. Verify five distinct banks using the reversible legacy CR35/CR51
   isolation test; restore original bytes.
6. Capture register state (0Dh), then publish native screen PDEVICE.
7. On shutdown/failure, disarm callback, release assisted save/restore
   (4007h), remove hook, and close screen/session.

A mode-reentry callback invokes native BIOS E9h (69h with no-clear bit),
verifies mode and original hardware/layout, restores banked registers,
replays the shared 256-entry palette and invalidates the bank cache.
It performs no framebuffer copying, drawing, DOS log I/O, USER/GDI
calls or acceleration commands. Failed reentry quarantines aperture
access. Background notifications suspend timer cursor work; foreground
and restore notifications invalidate cached bank state.

4003h/4004h are public critical-section notifications, not a private
unregister protocol. 4007h reverses assistance; it is not demonstrated
to unregister service 0Ah. No registration retry in the same Windows
boot after a 0Ah attempt. Fixed resident state is retained with the
DISPLAY module and the callback disarmed. This does not claim safe
unloading/reloading, DOS-box switching, or arbitrary OEM VDD support.
See the Windows DDK INT 2Fh notification descriptions; the private
0Ah/0Dh contract is derived from the supplied exact OEM pair.

DOS and Standard retain CR6A banking and their existing optional engine.
Enhanced remains trial-key gated, software-only, no VESA. No duplicated
drawing code, and no OEM binary/code distributed.

## Validation

Full host test-all passed (234 PASS reports), including all existing
standalone regressions. S3 ASan/UBSan and lifecycle bridge scenarios
passed with leak checks disabled (no dynamic allocation).
New tests model registration success/failure, callback reentry,
palette replay, no aperture traffic, hook chaining and full register
preservation. The assembly models are source-level tests, not native
assembly or VMM emulation. Native Watcom build, NE/map audit and a
working Enhanced desktop are not yet verified.

## Next native test — one Enhanced boot

Use a disposable VM snapshot, the previously logging Palettium INI
with the exact OEM VDD/grabber entries, rather than repeating the
already proven OEM control. Keep the original OEM S3 files installed.
Build:
    sh tools/build-palwin31-complete.sh ~/Downloads/vga.drv S3T64

Install tests/exes/PS3T6431.DRV. [boot] display.drv=PS3T6431.DRV;
386grabber=S3911GRB.3GR; retain the installed OEM 286 grabber and
[386Enh] display=VDDS3764.386. Preserve all other settings.

    [Palettium]
    VRAMKiB=4096
    S3TrialEnable=7641
    S3EnhancedStartup=7642
    S3Accel=0
    RenderTrace=1
    HangTrace=0
    CursorMailbox386=1
    CursorTimer=1
    CursorScanBatch=1

Delete old C:\PALLOG.TXT and run WIN /3. Expect the v0191 S3 build
marker and VDD lookup, hook, assist, 0Ah success, legacy bank smoke,
0Dh return, Enable0 return. If desktop appears, check mouse, a menu
and simple Paint drawing, then exit. If it hangs, save PALLOG.TXT
if available and report visible behavior; if absent say so. No
second mailbox/config test, Standard repeat, DOS box or map upload.
If the build fails, send the compiler/link/audit error instead.

## Native result and next boundary

The reported v0191 Enhanced run passes native startup, normal desktop
drawing and shutdown. Both provided logs are preserved in evidence.
No callback invocations were recorded. Test full-screen DOS round trip
on the exact same binary/settings next, before introducing engine
ownership/register state into the Enhanced route. Avoid changing
configuration or building a new candidate solely for this test.
