# v0284 — documented early cursor metadata service

Read docs/v0284-startup-cursor-services.md. User's v0283 native
ISABugger trace 63:03 gggggggG-rrrrrrRr proves terminal refusal
of VDD_Hide_Cursor at most recent Device_Init. The documented
window presentation metadata does not require physical ownership.
Admit only cursor hide and caret tracking for the registered,
exact creating system lifetime during HOOKED/CHECKED startup.
Preserve actual preference state, all scope gates and strict
physical map/owner policy. Further service failure trace stages
66, 67, 68 distinguish ingress, admission/scope and execution.
VGA and ET4000AX selected native host regressions exercise both
phases, refusal cases and unchanged hardware state. No new
chipset-specific glue, unsupported service fake success, or
D000 reservation. Real native boot remains pending.

Next: apply v0284 overlay to v0283; rebuild and pack using
--board et4k --system-only-lab --trace-isabugger; replace the
installed PALVDBG.386, same known working stock VGA baseline
except selected VDD, cold boot and run WIN /3 /B. Record the
full ISABugger status bar before reset if unsuccessful. Actual
ring-0 service scope, remaining startup including firmware/BDA
capture, matched API/display/grabber, and multiple VM lifecycle
remain to be qualified. Do not confuse host regression success
with working native VDD.
