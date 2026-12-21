# v0315 — private DOS text display changes

The maintainer reported that both v0314 checks passed and the lab VDD packed. Apply this incremental overlay over v0314. On the Watcom host run

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters tests/exes/video-registers-test
    ./tests/exes/video-registers-test --windowed-update
    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger --trace-com2
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger --trace-com2

Expect the “private text frame” PASS line once for VGA and once for ET4000AX. The candidate file is `build/vdd-raw/et4k/PALVDBG.386`. Keep the tested v0309 `C:\WINDOWS\SYSTEM\PALVDBG.386` installed. A system-only boot cannot generate the windowed guest event.

The first check requests delivery of the current page. Later checks compare against the last frame acknowledged for that exact guest. The two snapshots are owned by the update provider per guest. An outstanding delivery freezes its snapshot. Matching completion promotes it on success or discards it on failure. A later check then sees intervening writes. Leaving windowed mode, stopping a guest, or closing the session invalidates any outstanding completion. All timer, capture, delivery and completion callbacks are serialized. Providers copy any needed frame data before returning. The native event must carry the ref and ticket, check its validity before delivery, and arrange ordinary polling after completion or failure.

The supported view is the firmware-qualified mode 03h, page zero, 80 columns by 25 rows, with its original scanout organization. The comparison includes character/attribute bytes, cursor shape and location, hide state, active font-map glyph rows, attribute palette, pixel mask and DAC. It ignores index selectors, off-page bytes and font padding. A change to an unused glyph or DAC entry may request a refresh. Page flips, changed layout registers or ET4000AX extensions outside the accepted seed layout cause capture to fail. A partial read cannot promote a frame.

Next bind the native input and VM-time callbacks, priority VM event, shell display-change consumer and completion for a real windowed guest. The strict build still has an unresolved Check_Update_Soon service. The native lab remains system-only. The next useful Enhanced-mode test needs a guest that can display text and receive the event.
