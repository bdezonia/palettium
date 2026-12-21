# v0314 — one early change check per windowed DOS VM

The maintainer reported a successful v0313 local build. Apply this overlay over v0313. On the Ubuntu/Watcom host run

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters tests/exes/video-registers-test
    ./tests/exes/video-registers-test --windowed-update
    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger --trace-com2
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger --trace-com2

The focused test exercises VGA and ET4000AX. Look for the windowed DOS update timer PASS line twice. The packed candidate is `build/vdd-raw/et4k/PALVDBG.386` and its eventual guest path is `C:\WINDOWS\SYSTEM\PALVDBG.386`. Leave v0309 installed. The system-only build has no DOS window or matched display-change consumer to exercise in 86Box.

## Implementation

The shared Win3.1 dispatcher can now accept a hint for a runnable windowed guest when its session supplies timer arm, cancellation and change-check operations. The first accepted request asks for five milliseconds of that VM's execution time. Later hints retain both deadline and poll count. The fourth eligible current-VM INT 16h status poll (AH=01h or 11h) retires the timer before requesting a boosted check. Expiry consumes the timer before requesting the ordinary check.

A pending check carries a registry generation and session-unique ticket. A delayed callback from a previous timer cannot consume the next check, even if both use the same VMM timer handle. Successive VM generations can reuse the same guest record. Mode change to full screen, suspension, termination and session shutdown cancel pending checks. An unsupported provider, failed arm or exhausted ticket space refuses the request. A failed change check propagates to the caller of the timer or poll adapter.

The focused host test drives the real service and guest lifecycle on both boards with controlled timer and change-check callbacks. It covers both completion orders, duplicate hints, failed arm and check, unrelated polls, mode change, VM suspend/resume, termination, teardown and handle reuse. Production adapters must serialize these entries as described in `pal_vdd_session.h`. The native lab retains its full-screen-only contract.

## Next checkpoint

Implement change detection against a privately backed windowed guest and its last acknowledged display state. Cover control/cursor changes, modified bytes and a clean check. Then bind the native VM timer, INT 16h hook, and matched shell display-change event and completion. A useful 86Box test will show a real hint and check in the windowed DOS VM and visible output after a change.
