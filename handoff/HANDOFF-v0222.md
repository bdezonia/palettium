# v0222 — native profile selection from accepted QUAL reports

Read docs/v0222-native-capability-profiles.md. Both native
v0221 reports accepted, preserved verbatim in
handoff/evidence/v0221-{IBM,ET4K}-QUAL.TXT: IBM 5/5, ET4K
6/6, text restored, exit zero; sampled mask 19/19 each,
DAC TRIPLET each, routed write latch retention 8/8 each.
ET bit7 inverse VR 400000/400000, IBM bit7 zero sampled,
status DE/VR transitions with screen-off clear and set.

ET KEY disable did NOT block AC16 or bank access in observed
configuration; status0=10 and mode-control FF throughout.
Do not generalize to every protected register/adapter or
pretend arbitrary KEY writes can be restored. No new native
test requested.

New vga_guest_profile.[ch] explicit tested-configuration
presets, selected by caller plus capacity; no automatic chip
detection, no universal default. Shared timing bit7 policy
and shared DAC commit/route capability fields. Real host
ownership tests use buffered DAC and preserve pending RGB
prefix across grant until final byte. Routed replace remains
bank-zero and restricted; no broader chained writes.

Next: public VMM adapter and independent guest dispatch,
clock conversion, trap/mapping boundary, PALPROBE native
loader pending. C89, no VESA, no S3 OEM acceleration debug.
PALVCTX unchanged at v0221.

Validation: full test-all exited zero (277 PASS lines).
Final additional read-mode-1 route refusal guard retested in
focused strict-C89 suite and ASan/UBSan (both passed, leak
detection disabled due to sandbox ptrace). Evidence included.
