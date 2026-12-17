# v0265 — ordinary layout transitions without discarding old scratch history

Read docs/v0265-ordinary-layout-transition.md. A prospective check of
ordinary standard VGA data writes uses the same pure hardware row
callback; only when existing writable blocks would become unknown
must the Windows physical-owner adapter perform a real VMM aperture
fence before forwarding the OUT. It retains the verified backing and
all previous possible write coverage, clears only active exposures
after complete proof, and remaps via the existing demand route. Both
IBM and ET4000 models demonstrate A000-to-B800 programming and exact
VRAM/latch capture/replay, plus real-shaped fence failure suppression.
Known bank changes do not acquire this additional fence. No new
chipset-specific Windows code or native assembly.

The temporary candidate check never grants memory, and unknown/
contradictory state after prior exposure still forfeits old evidence.
Sequencer reset, Misc/clock, and extended mode transitions need explicit
mapping requalification; no broad BIOS-mode or full-capacity writable
DOS guarantee. Unqualified interim page grants still forfeit evidence.
Next implement reset/configuration revalidation while apertures are
closed, then a shared scratch-protection/mediation policy. Retain the
normal native VDD route and no VESA/private renderer lease.

Include maintainer's v0264 host build portability fix: allow explicit
compiler stack protection runtime symbols in host-only base link
check; user reports corrected build working. See handoff/VALIDATION.md.
No new native VM test requested and no installed driver changes.
