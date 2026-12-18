# v0272 — documented Win3.1 backing and native-frame admission

Read docs/v0272-retirement-backing-proof.md and v0269 controlled test.
Clean reboot produced valid v0271 native PALRET report: early global
D0 changed from 0 to 00010000, persisted in system/global claims,
observed 0FFF (hook installed), identity PTE 000D0007. Refused during
backing preparation (reason 2), no guest arm or retirement.

Microsoft KB Q78325 documents lack of general Win3.1 U/S protection.
Drop only the unsupported U/S=0 assumption on owned PG_SYS and
native client-frame PTEs, not present+writable, exact handle/count/
address/PFN, frame/callback/current VM, alias and guest closure
proofs. Check owned frame freshly before map, fail closed even
on unwritten PTE output. Record distinct allocation refusal and
client/ARM stage plus raw PTE/address evidence. v0271 reservation
unchanged. Rebuild both diagnostics, expected version 0272, cold
boot disposable VM, same config and single DOS prompt/test.
No production upper-memory requirement, no chipset-specific code.
Actual client retirement still pending. On native PASS, resume
shared live owner access/latch/scratch mediation, not D0 dependence.
