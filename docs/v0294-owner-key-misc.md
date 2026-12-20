# v0294 — observed Misc read during physical KEY enable

The v0293 ET4000AX screenshot showed C9:CC, green 67h, red 82h.
The owner received an IN from 03CCh returning 67h after the KEY
prefix. v0293 rejected any intervening read, even one matching
Misc. We do not yet know whether the shadow matches or which
operation follows. BOOTLOG(20261220-045200).TXT has 779 bytes,
identical to (10), ending at LoadSuccess = DISPLAY.drv without
INITDONE=Display. The new trace establishes the change in path.

## Pending state

The v0221 enable-interrupted experiment and v0222 profile results
cover a Misc read between the two enable bytes. The existing
1 MiB ET4000AX backend now opts into one such read. The check
uses the actual byte returned to the caller and requires equality
of all eight Misc bits. No extra read, replay or shadow update.
The generic owner map allows at most one board-approved read,
with all apertures closed. No other adapter opts in.

The active A0h suffix and post-write Misc and bank checks remain
mandatory. With a matching 67h the expected port is 03D8h.
Repeated, contradictory or unrelated reads still report C9.
D9 reports an unexpected OUT or failed completion check.
7F:page green 03 indicates page demand after the prefix, while
green 67 indicates demand after the observed 67h read. No change
to guest policy, capture eligibility or reset recovery.

## Shutdown evidence

Red 82h in v0293 was a generic terminal failure. It cannot
identify which outer control check failed. v0294 keeps the low
freeze nibble and the first failure, including through nested
callbacks. Only the traced lab display changes. Read the upper
nibble as follows, superseding the v0293 generic code.

| High nibble | Meaning |
| --- | --- |
| 0 | No result |
| 1 | Terminal control ingress refused |
| 2 | Exit OK without verified entry restore |
| 3 | Control ingress leave failed |
| 4 | Entry restored and release path completed |
| 5 | Sys_VM_Terminate control failure |
| 6 | System_Exit control failure |
| 7 | Sys_Critical_Exit control failure |
| 8 | System_Exit returned OK with runtime failure flagged |
| 9 through F | Specific v0293 teardown stages, unchanged |

No native shutdown repair claimed. Even 4 does not prove DOS
health. A failed session still requires cold restart before log
collection. Host checks cover both IOAS choices, direct and
interrupted completion, exact returned accumulator and I/O count,
partial page demand, invalid reads, wrong suffix and changed bank.
Trace sink tests cover sticky inner and outer failures separately.
