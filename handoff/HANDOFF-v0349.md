# v0349 Frozen text rendering

Apply over v0348. Keep the current PALRET setup and tested PALVDBG.386 unchanged.

    cd ~/dev/palettium
    make -s -f makefiles/Makefile.videoregisters private-page
    python3 tools/build_win31_vdd_raw.py --board et4k --private-guest-lab

The result build/vdd-guest/et4k/PALGRAW.386 is a raw link only. Do not install. No Windows test this round.

pal_win31_vdd_copy_text is an internal serialized copy to trusted resident storage. A matching VM generation and ticket select a sent frame or the last successfully acknowledged frame. Queuing a new update preserves the previous repaint. Completion and lifecycle invalidation retire old tickets. Never pass an unchecked client pointer to this function.

pal_grab_text.c runs outside the resident build. It converts a copied 80x25 text image to 400 top-origin rows of 320 bytes each and a 16-entry BGR0 palette. The caller supplies cursor and blink phases. This normalizes glyphs to eight dots, omits ninth-column replication and cursor skew, assumes six-bit DAC components and skips hidden images. The fixture exercises both boards, stale generation and ticket refusal, simultaneous update and repaint, color mapping, cursor, blink and destination bounds.

Next verify the actual Win3.1 WINOLDAP/3GR exports, calling conventions, VM identity and paint context. The Windows 3.0 Virtual Device Adaptation Guide chapter 18 (https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/) is historical background only. Establish how to select the frame before SHELL completion. Add a validated bulk transfer to Win16-owned memory, then paint through GDI. No PM transfer, loadable grabber or native paint is claimed here.
