# v0290 — require restored owner-map provenance before publication

## Confirmed native evidence

User carefully rebuilt and installed v0289 and verified the new
pal_vdd_lab_layout MAP symbol. Fresh screenshot still 75:00,
green 15h, red 02h. BOOTLOG(5), (6), (7) are all 779 bytes,
SHA256 32eb048f964eb22f9e7d6b644aac07a3b366d85a155cd109c2bfe2ddeb0e990e.
They end after INIT=Display and LoadSuccess = DISPLAY.drv, without
INITDONE=Display. Treat this as repeatable; do not ask for another
installation check or edit SYSTEM.INI based on this evidence.

v0289 would show E0..FF on a page-admission UNPROVEN with a
valid register shadow. The remaining 75:00 means that the
extended diagnostic could not obtain that shadow (assuming the
confirmed new implementation is executing). This does NOT
establish which owner-map seed precondition or later event failed.
Inactive-window handling is a sound shared correction but did not
change the native result.

## Defect and correction

The runtime always chooses a hardware-side physical owner-map
adapter. The shared Windows context restore called the hardware
seed after ending the bus transaction, discarded its boolean result
and returned success. Runtime arm checked only configuration
stability (a freshly cleared owner map is STABLE); page admission
was the first use to reject a missing register shadow. This violates
the restored-owner publication contract.

Make the selected seed part of the same fenced restoration
transaction. Return a specific pure seed result, and end the bus
transaction unsuccessfully if the required seed cannot complete.
Do not publish any owner/mapping on that path. A deliberately
unbound port-only host context retains its previous explicit
behavior, never direct-page admission.

Add a separate shared epoch-status check for bound adapter, valid
shadow, valid tracking and matching immutable backing. Require it
at positive runtime route publication and direct projection;
configuration stability and provenance are independent. No new
register, VRAM, VMM or scheduler action for these checks. Ordinary
capture/restore, reserved windows and the chipset boundary remain.
No re-seeding from stale data after an unknown event or new grant.
A failed seed cannot be made into success by marking an image
valid, ignoring the board or changing the backing provenance.

## Diagnostics for the next native run

* 4C:01..06 — otherwise-restored image cannot seed selected map:
  01 unbound/missing required adapter ops, 02 image or binding
  mismatch, 03 missing/mismatched backing, 04 missing/aliased
  verification workspace, 05 board seed refused, 06 coverage
  cannot begin. Original failure frozen through cleanup.
* 4D:01..07 — epoch is not ready at positive runtime route arm.
* 7E:pp — epoch is not ready at page admission. pp is the
  actual A0..BF page, and the green LED byte is epoch status:
  01 absent map, 02 unbound map, 03 no register shadow,
  04 invalid register shadow, 05 invalidated epoch,
  06 no backing coverage, 07 backing capacity mismatch.
* E0..FF retained for UNPROVEN with a valid epoch and the
  same layout detail/flags as v0289. Other v0288 diagnostic codes
  retained. There is no silent 75:00 fallback for a real A0..BF
  UNPROVEN fault in the new traced path.

The packer now requires pal_vdd_lab_layout in traced binaries
in addition to the preceding lab markers. Same PALVDBG.386
output name, no additional installed or diagnostic files.

## Validation

Both actual selected system-platform host fixtures inject a
board seed refusal after complete initial capture, deliberately
using the registered operations interface (not an alternate
bootstrap). Assert exact RG_VIDEO_RESTORE_FAILED, valid captured
image, no route grant or publication, faulted bus and invalidated
scratch. Separate fixture drops the register shadow after normal
bootstrap, reproducing the old 75:00 class, and checks the new
7E:A0 (green 03) refusal before mapping or physical access.
Explicit absent-map fixture yields green 01. Normal text and
graphics initialization, transitions, mapping proofs and image
round trips still pass.

127 PASS lines in video-register suite including chipset boundary;
14 PASS lines in native suite, 3 LE packer tests. Both traced GNU
32-bit selected native link graphs resolve. Strict production
Check_Update_Soon still explicitly unsupported. No Open Watcom
or actual 86Box runtime available in the execution workspace.

This corrects a real failure-propagation defect and prevents
startup from falsely reporting a usable owner epoch. It is not
proof that the specific native seed failed or that the desktop
will appear. New evidence will identify whether boot-time seed,
route publication, later epoch loss or actual layout is blocking.

## Native repeat

Apply overlay, rebuild and pack as before, replace same PALVDBG.386
in same Windows system directory. No other setup or naming changes.
Cold boot WIN /3 /B. Report full status bar and a fresh BOOTLOG if
created, or normal desktop/exit behavior if successful. No DOS apps
or grab hotkey pending a verified normal handback.
