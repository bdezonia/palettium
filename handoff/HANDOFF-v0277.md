# v0277 — shared resident startup and native page dispatch

Read docs/v0277-selected-runtime.md, this handoff and NEXT-PHASE.md.
The new pal_vdd_runtime composition joins real control startup, resident bus
and backing allocation, system capture/replay, map fence/arm, native I/O,
native page route and deferred switching. Both hardware models are
host-qualified. Early Sys_Critical_Init is global registration only, without
a system VM identity; Device_Init proves identity/version/local inheritance.
Page hook can now dispatch DIRECT, MEDIATE and private V86 with explicit
native completion qualification; attempted/uncertain faults are quarantined.
pal_v86_native and the CopyPageTable shim are independent of PALRET/D000.

Important: actual selected native global binding and VDD public services,
PM alias/scheduler/debug authority, complete VM lifecycle and safe terminal
disposition, audited LE link and actual boot remain pending. There is no new
installable replacement VDD or native runtime proof at this checkpoint.
Retain v0272 isolated PASS as the native retirement qualification.

Next complete selected native board/OS composition and the Win3.1 VDD
service and PM contract, then audit the real LE link and attempt first system
boot. Prefer integration milestones to further isolated hardware experiments;
only extend hardware routes for an observed concrete blocker. Keep chipset
backend and common OS/policy split. No repeat D000 probe requested.
