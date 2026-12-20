# v0293 — fenced physical owner sequence and shutdown trace

The v0292 86Box run showed D5:BF, green 03h, red 82h. The first
owner loss changed from the v0291 inactive selector to an extension
OUT of 03h at 03BFh. This matches the KEY enable prefix used by
the ET4000AX board binding. The screenshot cannot identify the
following byte or the caller. BOOTLOG(10) ends after DISPLAY.drv
loads during INIT=Display. Its 779 bytes match (9) exactly. The
maintainer suspects (9) was stale. Do not use it to date the failure.

## Owner path

The sole selected ET4000AX 1 MiB profile starts with KEY enabled
by the restore path. A repeated enable is a candidate for retaining
that existing state. See v0219, v0221 and v0222 for context and
observations. Mode-control readback FF is not an unlock oracle.

The board recognizes the prefix in the pure write forecast. Its
row projection rejects non-bank candidates, so an exposed map must
be fenced before OUT. The actual observed prefix enters shared
pending state only from a stable, closed epoch. No extra reads
occur between bytes. Page mapping, live bytes and capture are
blocked. Only an immediately following A0h write to the active
03D8h or 03B8h mode port may finish, with matching actual Misc
and unchanged 03CDh bank. The original OUTs are neither dropped
nor replayed. Completion preserves coverage and permits ordinary
page admission on demand. The observer does not synthesize KEY,
recover blocked configurations, support disable, or virtualize
guest KEY state. A valid pair on this physical owner path is a
profile assumption pending actual Windows verification.

## Reading the next traced lab run

- C9 or D9 indicates an interrupted sequence or failed completion
  check. Right and green identify the event as in v0291. An
  intervening read is deliberately unqualified.
- 7F:page with green 03 indicates page demand before completion.
- Existing C/D reasons, layout and service reports otherwise stand.
- Red low nibble preserves the freeze reason. The upper nibble
  records the first terminal failure, even if later callbacks fail.

| Upper nibble | Outcome or first failure location |
| --- | --- |
| 0 | No result observed |
| 2 | Exit OK without verified entry restore |
| 4 | Verified entry restore and release path |
| 8 | Generic terminal failure, including nested control |
| 9 | System VM termination gate |
| A | Sole-system roster or rejected VM |
| B | Entry restore preconditions |
| C | Physical authority, scope or fence |
| D | Hardware context restore |
| E | Switch close or BIOS data restore |
| F | System storage release path |

No change to shutdown decisions. Even 4 does not certify DOS health.
Host checks cover both IOAS settings, actual fence order in the
mock bus, incomplete and interrupted transactions, wrong port,
wrong value, bank and Misc changes, standalone suffix, mapping
after completion and sticky red failure detail. Native run pending.
