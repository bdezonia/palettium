# v0261 — dynamic scratch provenance

Read docs/v0261-scratch-coverage.md and the exact supplied native
v0260 ET4K LATCHREG log. CR22 returned zeros 16/16; independent
oracle+VRAM checks 16/16 PASS. Do not try CR22 again on this ET4K.
Speculative resident direct-read option removed. Isolated shared
prototype/test retained as optional future documented clone facility.

Native-shaped owner page routing now tracks monotone possibly written
canonical row groups relative to verified last restore, including bank
changes in qualified sequential modes; existing qualified bank-zero
routed replace profiles also admitted. On capture selects untouched
row's original bytes from prior private store, then existing latch
save/repair. Exhaustion or unknown mapping fails closed. Explicit
profile selection required, not inferred from hardware ID or capacity.
No native installation or broad test requested for this overlay.

Next: fast sparse packed nonzero read/write-bank row qualification,
then use verified math for actual Windows renderer modes; handle
ordinary BIOS/extension transitions and full-capacity DOS ownership.
Do not revive retired private protocol. Keep common C89 algorithms
and narrow chipset-specific mappings; no VESA.

Validation: full host suite exit 0, 372 PASS lines; 165 native
jobs planned (not executed). See handoff/VALIDATION.md.
