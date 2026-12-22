# v0319 — ordinary windowed DOS display checks

## Native checkpoint

The [v0318 DOS report](evidence/v0318-poll-pass.txt) records Attempt=1 Ticket=1 Stage=3 Hook=1 Polls=4 PollWon=1 TimerFired=0. The fourth qualifying BIOS keyboard-status poll canceled the five-millisecond timer, and the shell acknowledged that ticket's display event. The [screenshot](evidence/v0318-window.png) shows the test line and PASS in the Windows 3.1 DOS window. The [boot log](evidence/v0318-boot.txt) records VGA.DRV loading. v0317 separately demonstrated the timer winning. Both runs used a diagnostic start and the stock VDD supplied the DOS window.

## Apply and check

Apply this overlay over v0318. On the Ubuntu host run

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters tests/exes/video-registers-test
    ./tests/exes/video-registers-test --windowed-update

Expect “ordinary window polling finds a text write without input and resumes after early checks” for the VGA and ET4000AX guest lifetimes. The test uses a controlled VM-time provider. There is no new guest program or driver to install for this checkpoint. Keep the tested v0309 PALVDBG.386 baseline. PALDISP still exercises the two paths already qualified.

## Session behavior

A platform can configure ordinary_ms in PAL_VddSessionConfig to select ordinary checks in guest execution time. At zero the provider retains the v0318 contract. A nonzero value opts into the session managing timers for initialized, runnable windowed guests. No production polling interval has been chosen. The 40 ms in the test distinguishes an ordinary timer from the five-millisecond input timer.

Window entry, guest initialization and resume can start one ordinary timer. A hint replaces it only after the provider successfully arms a distinct early timer. During that short overlap the provider must support independently cancellable handles and serialized publication. A failed early arm preserves the old deadline. The ordinary timer has zero eligible keyboard polls. Expiry reads the guest's private text image. A clean read or a failed capture schedules the next ordinary interval. A changed frame waits for its matched shell completion before ordinary polling resumes. A failed submission or negative acknowledgment leaves the previous display baseline intact for retry.

Leaving the window, suspension and teardown invalidate outstanding work. Stale callbacks cannot consume a new deadline. A timer-allocation failure with no remaining timer is surfaced by the synchronous scheduling API. Mode notification, resume, a subsequent hint or an eligible input poll can retry. An asynchronous shell completion has no return channel to its caller.

This implements the session scheduling policy. The probe's native assembler still arms a fixed five-millisecond timer. Next adapt that native timer to the configured ordinary interval and bind serialized callbacks to a guest-capable VDD session. The end-to-end milestone still requires a real caller hint, Palettium-owned DOS video state and matching grabber.
