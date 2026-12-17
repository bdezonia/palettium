# v0259 — physical owner port completion

Read docs/v0259-owner-ports.md first. Physical owner scalar port
I/O uses the resident owner backend and feeds actual byte events to
the existing AC/DAC access tracker. Indexed OUT uses an exact native
word operation. Nonowner I/O continues through the private guest
model; no direct fallback. Native page hook now requires the same
context and invalidates scratch evidence before direct mapping.

Important remaining blocker: direct video-memory writes bypass
scratch tracking, so normal latch-preserving capture cannot yet
follow a direct writable mapping. Do not claim full-screen DOS VM
switching or installed-driver readiness. Next implement a real
system-driver scratch reservation contract and address foreground
DOS latch handling, following existing documented VDD semantics.
See referenced DDK and Windows VGA VDD analysis. Do not revive the
private selector/interval protocol. No production driver change,
no user native test requested for this overlay alone.

Validation: full host suite exit 0, 363 PASS lines (including
both VGA and ET4000 native-shaped owner port and direct-page hazard
fixtures). Seven native bus shims byte-audited, 165 planned native
jobs. GCC freestanding 32-bit C89 syntax with Watcom keyword/limits.h
stand-ins passes. No actual Watcom build or 86Box runtime test.
