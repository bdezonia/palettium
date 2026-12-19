# v0286 — native grab callback registration

Read docs/v0286-system-only-grab-registration.md. Actual native
v0285 trace 68:02, green 03 red 02 (black display, later quit)
identifies VDD_Get_GrabRtn execution refusal. Platform omitted
grab provider; the old trace also covered shared live gate.
Documented interface: registration has no input; ESI returns
permanent callback. Shell later calls near callback with EBX,
no result; unsupported grab may do nothing. Lab vetoes DOS VMs
and has no VMDA consumer: supply honest no-capture endpoint,
not fake screen grab. Input EBX irrelevant for lookup; live
sole-system, exact lifetime and runtime gates preserved. Native
assembly returns resident relocated address, packer verifies
callback and pointer. Both boards, no hardware changes.
69:nn now separates rejected runtime gate from 68:nn provider/
execution refusal. No claims of functioning DOS capture.

Rebuild/pack same traced lab, fresh PALVDBG.386. Cold boot
WIN /3 /B with logo, stock VGA display/grabber and sole VDD
replacement, no UMB. Report full status bar if exit/hang.
If desktop appears, exit normally and report readable prompt;
no DOS apps or screen grab hotkey tests yet. Continue v0287
from actual next boundary; production matched service/client,
VMDA, guest ownership and handback still unqualified.
