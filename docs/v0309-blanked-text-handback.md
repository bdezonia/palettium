# v0309 — blanked B800 text access

## Native observation

The v0308 BOOTLOG reaches Program Manager and final USER initialization.
The operator confirmed that moving the mouse triggered the crash after
Windows returned to DOS. The pre-movement card reads 0A:20, green 04h,
red 42h. The matching serial header records a B8h page refusal with no
previously exposed aperture pages. Its cached register snapshot is

    Misc 67
    SR00–04  03 20 03 00 02
    GC00–08  00 00 00 00 00 10 0E 00 FF

Only SR01 differs from the text tuple measured in v0307. Its sole set
bit is Screen Off (bit 5). The serial file is 4096 bytes and ends during
the event listing. The red LEDs give the VDD's later System_Exit result.
The capture identifies a video mapping fault before the mouse-triggered
crash. The effect of correcting that fault on DOS stability remains a
native test question.

[Serial capture](../handoff/evidence/v0308-serial.log) ·
[Status](../handoff/evidence/v0308-202510-status.webp) ·
[Boot log](../handoff/evidence/v0308-022700-BOOTLOG.TXT)

## Implementation and verification

After the verified system-only text KEY sequence, the AX backend accepts
SR01 equal to 00h or 20h for the qualified B800 odd/even decoder. Blanking
affects display output. The decoded B800 window, odd/even addressing,
plane selection and dirty-row calculation use the same values in both
states. Other clock bits still disqualify this layout. The A000 font tuple
continues to require its measured clock. The diagnostic uses the same
clock predicate for text comparisons and retains the full observed byte
for an unsupported setting.

The focused host regression replays the text reset, KEY disable, A000
font access and transition back to B800. With SR01=20h and no exposed
page it verifies the B800 PTE and dirty coverage, then unblanks. It also
exercises refusal of a blanked font tuple and other text register
mismatches. The serial-header test passed. Full-suite execution and
Watcom/native testing are left to the owner.
