# v0283 — first system boot failure diagnostic

Read docs/v0283-native-boot-trace.md. v0282 true first run under
confirmed working stock VGA baseline and only PALVLAB.386 as
[386Enh] display: splash shows, immediate exit, no fresh BOOTLOG.
Earlier bootlog had old PET4K31 and INI had duplicate display keys;
user corrected via SETUP and verified *vddvga. Actual failure
unknown. Do not change VDD assumptions without evidence.

Explicit --trace-isabugger lab-only build records current native
control/startup/claim/bootstrap stages, first terminal refusal,
and failed public/PM/I/O/page callbacks on a dedicated 86Box debug
card. No new resident-memory reservation or separate probe. Red
LEDs freeze first veto/fatal or VMM exit without earlier failure.
Build and pack with same --board et4k --system-only-lab
--trace-isabugger flags, output PALVDBG.386. Enable ISABugger in
86Box, copy new file and change only sole [386Enh] display entry.
Report full status bar after exit, before reset. If zero, verify
card/new binary first. Prior v0282 packed image remains unchanged
when regenerated. Real native trace link not possible here.
