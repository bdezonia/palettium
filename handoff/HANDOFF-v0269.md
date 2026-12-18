# v0269 — isolated V86 retirement probe

Read docs/v0269-native-retirement-probe.md. Win3.1 documentation
explicitly disallows Hook_V86_Page on the GVDA reserved RAM used
by PALMAP; PALRET uses one separately assigned D0000h diagnostic
page, guarded against VMM claim/PTE conflicts and requiring an
operator-verified unused upper-memory range in a disposable VM.
Own fixed fallback page, exact known two MOV code sequence,
current-VM/client pointer and low/high code/target PTE checks,
actual candidate frame mutation/readback, private byte and exact
IP/AH, DX sentinel/fault counters. RF records original and clears
only on successful known MOV (386 PRM); generic decoder unchanged.
Terminal unexpected faults and publication errors, no freeing
possibly referenced blocks. Strict separate opt-in native probe.

Host and LE fixture evidence, not actual Watcom or native proof.
**Next user action: build PALRET.386/PALRET.EXE and perform the
single controlled Enhanced-mode test in the doc, send PALRET.TXT
or build/failure details.** On PASS connect native frame boundary
to real private and physical-owner byte/latch/scratch transactions.
No production VDD change, no permanent reservation of VRAM,
no chipset-specific OS policy.
