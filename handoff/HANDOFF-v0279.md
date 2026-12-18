# v0279 — selected DDB entry and protected-mode callback transport

Read docs/v0279-selected-entry-pm.md and NEXT-PHASE.md. The actual
selected native C entry owns a single resident runtime, control/I/O/switch
contexts. It obtains and binds one complete platform configuration on
Sys_Critical_Init before global registration; incomplete config vetoes
without resource claims and cannot retry. Native PM thunk transports
EBX/EBP to checked common CRS prefix, checks system physical owner,
actual scope, frame pointer and PTE identity and publishes only the
policy's permitted GPR/CF reply. No OEM API policy or PM access grant
is fabricated. V86 API slot deliberately absent in PM-only staged DDB.
DDB uses DATA. Actual selected system+guest fixtures run on base VGA
and ET4000AX; protected-mode frame shape still needs real native proof.

New explicit manifest shared with actual resident GNU graph and Watcom
raw-link recipe. `python3 tools/build_win31_vdd_raw.py --board et4k --list`
shows sources and two mandatory provider roles. Both GNU graphs have
exactly two unresolved symbols: _pal_vdd_platform_config and
PAL_VDD_CHECK_UPDATE_SOON_SVC. The former contains substantive board,
native scope, PM alias/protocol, public services, clock, BIOS, message
mode, grabber and lifecycle work. No stub out. No Watcom here, raw LE
recipe not yet executed or packed/audited for replacement.

Next implement actual selected platform and essential PM/service policy,
qualified shutdown and image audit/pack; prioritize first selected system-
only boot rather than more generic interfaces. No repeated D000 probe.
