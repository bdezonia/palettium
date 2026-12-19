# v0287 — distinguish PM application notices from VM lifetimes

## Native checkpoint

The first fresh v0286 attempt appeared to repeat 68:02 and
an old BOOTLOG was inadvertently supplied. Binary inspection
of the installed PALVDBG.386 confirmed it did not contain
v0286's grab callback or pointer relocation. With the new
build actually installed, the user supplied **15:15
gggGgGgG-rrrrrrRr**: most recent control 15h, terminal
refusal (red 02h) in the selected control route. Thus the
previous public service blocker was passed. The black-screen
exit persists; this does not establish visible desktop,
fresh BOOTLOG, normal DOS return, or PM client access.

15h is Begin_PM_App; 16h is End_PM_App. Previous
pal_vm_events.h only named control messages 00h through 0Fh.
The system-only lifecycle fallback treated the next legitimate
notification as device-wide fatal. The shared register/VRAM
and native bus layers did not cause this refusal.

## Contract

Richard Norton, Writing Windows Device Drivers (1992),
pp. 121–122 (PDF page 133):
https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf#page=133

The 3.1 control table (corroborating VMM.INC values):
https://fileformats.org/code/program/386/#control-messages-and-segments-in-windows-31

Begin_PM_App announces a protected-mode application within
a VM, and EDX bit zero identifies a 32-bit client. CF-set can
veto application startup without killing Windows. End_PM_App
announces termination. VxDs may decline to process notices
unrelated to their device. These are not Create_VM/Destroy_VM
and not PM API invocations.

## Shared selected-platform policy

Keep video ownership and image allocation at VM granularity.
The explicitly system-only native policy recognizes these
two controls:
* Begin: admit the actual live, registered sole system
  lifetime/owner in the normal native control ingress. No
  new VM, allocation, snapshot, route, page/port permission,
  switch event, or PM API access is granted. Both 16- and
  32-bit client notices are metadata of the same VM. Refuse
  invalid starts using the documented application veto,
  rather than invoking a device-wide fatal handler.
* End: no app-local video resources exist to clean up. This
  is a no-effect notification, including cleanup of an
  unadmitted application. Do not resolve the VM or revoke
  per-VM state. Native control ingress/outer phase checks
  remain in place.

The general multi-VM policy still requires appropriate
VM lifecycle and platform qualification. No blanket acceptance
of all unknown controls or VDD services. Potential future
notifications include message mode (10h/11h), reboot
(12h/17h/18h), destruction/close notices (13h/19h),
debug query (14h), and power (1Ah). These have different
semantics; hardware-impacting notifications need their own
documented contract rather than a generic success fallback.
Actual PM API requests still use the separate PM dispatcher.
No changes to chipset code.

## Regression and next native test

Test paired and overlapping 16/32-bit begin/end notices,
pre-publication and invalid begin veto, current/roster/
generation/reentry mismatch, end for unadmitted start,
and end in terminating-but-live system lifetime. Both VGA
and ET4000AX, both text and logo entry fixtures. Assert no
owner, aperture, port, BDA, mapping, event, lease or snapshot
change; retain prior cursor and grab registration tests.
GNU graph and packed-LE audit remain independent.

Apply exactly over v0286. Verify per-version checksum, rebuild
and pack --board et4k --system-only-lab --trace-isabugger;
copy the fresh build/vdd-raw/et4k/PALVDBG.386 to
C:\WINDOWS\SYSTEM. Same ini and stock VGA display/grabber.
Cold boot WIN /3 /B; rename old BOOTLOG first at its current
location to distinguish a fresh log. If Windows starts,
exit normally, no DOS app or grab hotkey; otherwise send
full status bar and any genuinely new BOOTLOG. If 15:15
recurs with red 01h, the app was vetoed by our scope/state
gate; red 02h would indicate another terminal path. No UMB
or new probe. No real Watcom/86Box boot verified in host tests.
