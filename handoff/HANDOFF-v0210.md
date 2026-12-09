# v0210 — shared VGA/ET4000 context transaction

Read docs/v0210-video-context.md first. Native v0209 ACCESS
reports received: IBM VGA 256KiB 24/24 and ET4000AX 1024KiB
24/24, text restored and exit 0. ET4K unequal 3CD 32 restored
from 00 with unchanged inventoried configuration. Original
reports preserved in handoff/evidence. Watcom W124 corrected
with conditional UINT_MAX check and wide-host regression.

New shared C89 vga_context.[ch] combines access shadow, normalized
register image, full plane/latch image and observable scratch
provenance, with explicit terminal blanking and failure boundaries.
et4k_context.[ch] adapts existing ET4000AX inventory/plane functions
and explicit KEY verification hook. The existing owner manager
remains unchanged; production OS adapters do not call the new code.
Strict same-device, admitted configuration only. Callers must
supply authoritative scratch bytes or refuse the operation.

Host tests integrate the actual owner state machine and composite
transaction across IBM VGA and all three ET4K capacities. They
verify independent backing, bank/latches/registers/DAC/AC, initial
and resumed access phases, scratch updates, KEY reacquire after
reset and no grant on faults. Host only. No new native test
requested for this incremental patch; next standalone composite
test is a separate qualification milestone. Native PALPROBE
build/Enhanced boot remains independently pending.

Next: native composite qualification at known same-mode boundary,
then explicitly admitted timing transitions. Resolve guest access
effects before relying on scratch tracking, and prototype the
VMM integration using documented services. Keep portable C89,
OS-free hardware/raster, no VESA, no S3 OEM acceleration work.
S3Accel=0, unchanged original-resource build and Windows drivers.

Validation: host test-all exit 0, 256 PASS lines; focused
register/context test under ASan/UBSan exit 0 (leak check disabled).
No native compiler or emulator available in this workspace.
