# v0302 — one DOS reset qualification run

Apply the incremental overlay over v0301. In the project root on
the Watcom host, run `sh dos/build-vctx.sh`. With the disposable
backed-up 86Box VM powered off, replace its PALVCTX.EXE with
build/dos/PALVCTX.EXE. Leave the Windows installation as configured.

Cold boot to plain DOS, 80×25 text mode 03 page 0. From a writable
directory run `PALVCTX RESET ET4K 1024` once. Both memory and latch
passes run automatically. Power off and retrieve PALVCTX.TXT offline,
including on FAIL. Look for BUILD v0302. There is no COM2 capture for
this command.

Both v0301 cases stopped at a combined entry check before reset. The
v0302 measurement uses the established mode-1 latch path and preserves
independent full-VRAM results. See docs/v0302-reset-latch-witness.md.
Use the native results to decide which release-time checks can support
the observed SR00 and CR3F sequence. The latest Windows evidence is
still v0300 (D5:D5, green 3F, red 42). Desktop initialization and
normal DOS handback are pending.
