# v0283 — first real startup failure, opt-in out-of-band trace

## Native observations

The original v0282 first attempt had a stale BOOTLOG from PET4K31
and later duplicate [386Enh] display= lines. The user ran DOS
Windows SETUP, selected the stock VGA configuration, confirmed the
built-in *vddvga works, then replaced only [386Enh] display= with
PALVLAB.386. Actual result: splash screen appears, Windows exits
immediately afterward, no newly written BOOTLOG.TXT, no readable
error. This does not establish whether our VDD callback was entered,
which VMM init stage finished, or the actual reason for exit.

Do not guess that a missing service, aperture reservation, startup
BIOS mode, or the LE loader is at fault yet. The mode-03h BIOS
witness in the current platform is specifically suspect because the
WIN splash may have altered video state; that is a hypothesis only.
No behavior relaxed in this checkpoint.

## Opt-in trace in the actual VDD

86Box emulates the ISABugger debug card with two byte hexadecimal
displays and independent green/red LED banks. Its control registers
are byte-only I/O ports 7Ah (index) and 7Bh (data): left display 04h,
right display 02h, green 01h, red 00h. See
https://86box.readthedocs.io/en/latest/hardware/isabugger.html .
The explicit --trace-isabugger build flag is restricted to the
system-only lab provider; ordinary builds do not evaluate trace
arguments, do not write those ports, and retain all existing
production ownership checks. The trace is purely diagnostic, not a
VGA port, memory reservation, debug ISR, or permission/owner grant.
No additional D000 space or DOS TSR is needed. User must explicitly
enable that emulator card before running the traced image.

During control callbacks the left display is the current stage and
right is the detail byte. Green LEDs encode the most recent VMM
control message (binary MSB first). Red LEDs encode the freeze
reason: 01=control veto, 02=terminal failure, 04=VMM began exit
without our earlier terminal refusal. A first frozen result survives
later exit/callback activity. 00 red=progress only. No per-byte
diagnostic traffic on successful physical I/O/page callbacks.
No callback or terminal handling policy is changed; the 0Dh lab
stub now calls the diagnostic sink, then still invokes the original
nonreturning error service. The new packer audit verifies that call
and its target and requires the trace symbols when requested.
The old v0282 raw image still packs byte-identically.

| Left display | Right display / meaning |
|---|---|
| 10,15 | Control entry/dispatch, native message |
| 11..14 | Provider, runtime, public, PM composition |
| 19 | Last successful control message |
| 1E | Reentrant control refusal, message |
| 21..25 | Native error 1..5 (input/version/system/policy/sequence); resource error on right |
| 26..29 | VMM version/system check, reserve, register |
| 2A..2F | Claim identity/query/assign/readback; Device_Init identity and actual VM claim |
| 30 | Hook page, page number |
| 31 | Install port, low port byte |
| 32..39 | Resident bus, board, owner, registry, allocator, system backing, producer, context |
| 40..45 | System map bootstrap, authorize, fence, capture, arm, final transition |
| 46 | Read/validate video BDA |
| 47 | Observed BIOS mode in BDA |
| 48 | Observed columns |
| 49 | Observed row count minus one |
| 60 | Rejected page hook (page byte) |
| 61 | Rejected I/O callback (port low byte) |
| 62 | PM API refused, frame/scope/other failure |
| 63 | Ring-0 service refused, ordinal |
| 64:0D | Terminal unsupported Check_Update_Soon entry |
| 65 | Validated PM request with no matched provider, AX low byte |

Native resource errors (right digit after 24h policy error):
0 none, 1 input, 2 identity, 3 query, 4 conflict, 5 assign,
6 readback, 7 actual system claim, 8 page hook, 9 port hook,
0Ah sequence. No guessed success for any of these errors.

## One further native boot

From v0283 applied over v0282, on the normal Watcom host:

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger

The second command must report PASS and produces
build/vdd-raw/et4k/PALVDBG.386. This distinct filename avoids a
stale PALVLAB.386 installation. If the link/pack fails, send the
exact output; if pack refuses actual native shape, send fresh raw
and MAP. Do not install PALVRAW.386.

1. Power off the disposable 86Box VM. Settings > Other peripherals:
   enable ISABugger. Preserve the previously verified 1MiB ET4000AX
   and stock VGA display/grabber setup.
2. Copy PALVDBG.386 into C:\WINDOWS\SYSTEM, only [386Enh] display
   entry = PALVDBG.386. Cold boot and run WIN /3 /B.
3. After Windows quits (or if it hangs), capture the **86Box status
   bar**, particularly the two hex values and green/red LED indicator
   banks. Do not reset the VM before recording them.
4. Restore the known-good *vddvga entry or snapshot afterward.

If the card still shows 00:00 and all LEDs off after a cold start,
we did not prove entry to the instrumented C control path. First
confirm trace image/filename and enabled card; then investigate
loader/entry rather than changing the hardware logic. If the
display is nonzero, use the actual stage/first failure to fix the
real blocker. This is not another independent VxD probe.

Host trace fixed-port/freeze regression, native graph for both boards
(with and without trace), and packed LE synthetic v0282/v0283 shapes
pass. Actual Watcom trace link and Windows runtime remain pending.
