# v0288 — actual display initialization page boundary

Read docs/v0288-native-page-failure-evidence.md. User's
fresh v0287 trace 60:A0 green 15 red 02 plus genuine
779-byte BOOTLOG(3).TXT confirms stock VGA/GDI loaded and
USER's INIT=Display reaches first/next hooked VGA A0 page,
before INITDONE=Display. Prior Begin_PM_App blocker passed.
60:A0 alone cannot distinguish native ingress, reentry,
scope/owner classification, layout, retirement or map/PTE
audit. Do not guess a repair or relax authority.
v0288 retains precise actual page decision and already-read
PTE witness. Trace 70..7D encodes cause and pre/post high/low
alias flags, see table in docs. No additional hardware/VMM
reads, grants, mapping, retries or normal trace I/O. Both
selected boards and injected fault regressions pass.

Same traced build/pack/install, fresh PALVDBG.386; move old
BOOTLOG aside, cold boot WIN /3 /B. Report full status bar
and fresh log if present. Continue v0289 from the now precise
native data-plane failure. No DOS applications or screen grab
hotkey; no D000 reservation. Normal desktop/DOS handback and
production PM/services/guest ownership remain unqualified.
