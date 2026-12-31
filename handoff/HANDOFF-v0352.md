# v0352 Grabber ABI inspection

Apply over v0351. Viewer border and blinking passed on the native VM. Preserve the VM configuration and PALVDBG.386. No build or installation.

Copy C:\WINDOWS\SYSTEM\VGA.3GR from the VM to ~/dev/palettium/tests/exes/VGA.3GR on Linux. Keep the binary local. Run from the source root with Python 3 and GNU binutils.

    python3 tools/win31_grab_abi.py tests/exes/VGA.3GR > tests/exes/paldisp.txt

Return paldisp.txt. No VM rerun.

The older V7VGA.3GR identifies as 3.00. Its PaintScreen returns with four argument bytes removed and loads a far pointer at BP+6. UpdateScreen and GetDisplayUpd remove ten bytes with a far pointer at BP+12. SetPaintFnt removes twelve with far loads at BP+6, +10 and +14. Do not transfer these signatures to the 3.10 VGA.3GR until checked. The historical Windows 3.0 DDK Virtual Device Adaptation Guide chapter 18 describes UpdateScreen in terms of the extended paint structure. That description alone is insufficient to declare the complete stack interface.

The inspector reads file data only. It uses GNU objdump to decode 16-bit instructions from exported entry points, follows direct branches and treats calls as returning. It does not follow callees or resolve indirect jumps, NE fixups, or every segment layout. Reported pop values are observed RETF byte counts. BP and SI offsets are candidates only, as register values can change. Far loads alone cannot establish parameter meanings. Check all partial results manually. No live DOS VM transfer, replacement grabber or callback installation yet.
