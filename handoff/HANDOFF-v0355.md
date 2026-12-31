# v0355 Paint context

Apply over v0354. Keep PALRET, PALVDBG.386 and VGA.3GR unchanged.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters grab-context

After both PASS messages copy tests/exes/PALGRAB.EXE to A:\PALGRAB.EXE. Run it from Program Manager in Windows 3.1 Enhanced mode. Down should move the image up one text row. Cover and uncover it. Check both blinking elements, then press Up to restore the original position. The report reuses A:\PALDISP.TXT.

User confirmed the v0354 build and Windows run. Static findings from their 3.10 VGA.3GR, code segment 1, hexadecimal offsets follow. No Microsoft binary is shipped.

* PaintScreen 001C takes a far context. At 0096-00C2 the first word supplies the DC for GDI.45 and GDI.29 (PatBlt). The rectangle at +04 is left, top, right, bottom. Width and height come from differences.
* At 0059-0061 and 032A-0332 the words at +2C/+2E are subtracted before USER.165 (SetCaretPos). The viewer models them as nonnegative pixel scroll offsets.
* GetDisplayUpd 00E0-00FA loads EBX from +84 and calls through +68 with AX=3 and CX=0100. The buffer is at +1D6. UpdateScreen 033F-0347 uses AX=4 with the same EBX source and call target. The shared setup around 1EF4 also uses +84. These identify the 32-bit VM argument and the far service pointer. The VM argument is opaque. Do not assume it proves a current VM generation or that the stock service can consume our protocol.

Only 136 bytes are modeled, sufficient to read through +87. This is not a total size. The viewer supplies a trusted local buffer with a synthetic VM value and a null API slot. It uses the BeginPaint DC clip and restricts rows to the sample. It accepts no external pointer. A live adapter still needs selector bounds, matched private service negotiation, a generation and ticket check, and a validated copy before GDI. Querying a real update may precede DC acquisition. Do not require the viewer's DC at that stage in a native adapter.
