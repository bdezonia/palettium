# v0270 — correct native retirement probe initialization

Read docs/v0270-retirement-init-phase.md and v0269 native procedure.
Actual v0269 PALRET responded correctly but state=5 reason=1,
zero faults/retirements. User evidence in handoff/evidence.
Period docs establish the valid system-VM handle at Device_Init
and permit global V86 page assignment when unclaimed. v0269
wrongly required current/system proof in Sys_Critical_Init.
Now Sys_Critical_Init makes zero service calls. Device_Init
does exact handle/current, global/system claim and original
PTE checks, then guarded same D0 assignment and hook. Distinct
reservation detail and raw read-only bitmap/PTE observations
even on refusal. Unknown/partial assignments still veto init.
No safety bypass or alternate page. C89 native width guards
remove v0269 Watcom W124 comparisons; LP64 validation retained.
Staged selected VDD early phase assumptions separately need audit.

Rebuild both PALRET.386/PALRET.EXE and run the same disposable
Enhanced-mode test with an operator-verified unused D0 page.
Expected BX=0270; send PALRET.TXT. No production VDD changes.
If pass, qualify shared client/fetch/retirement and live
byte/latch/scratch mediation; if refusal, diagnose concrete detail.
