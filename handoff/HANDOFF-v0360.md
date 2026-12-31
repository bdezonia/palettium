# v0360 Win16 local register bridge

Apply over v0359. Keep PALRET, PALVDBG.386 and VGA.3GR unchanged.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters grab-calls

On PASS replace A:\PALGRAB.EXE with tests/exes/PALGRAB.EXE. Run A:\PALGRAB.EXE via Program Manager in Windows 3.1 Enhanced mode with a writable floppy. Check the local PM transfer title, color bars, blinking and Down/Up scrolling. Close and return A:\PALDISP.TXT. The test overwrites this report.

The v0359 build passed for the user. The viewer now queries INT 2Fh 1684h/000Ah and records ES:DI for diagnostics only. A nonzero address does not identify the provider. The assembly call target is always a procedure in its own code segment. No private request reaches the installed VDD.

Stages 1 through 5 cover refusal with carry and unchanged request, protocol negotiation, 373 exchanges for a literal transfer, byte-for-byte comparison of 8889 bytes and a one-query cache hit. The display uses the received buffer. The local test includes 376 calls counting refusal and negotiation. The host check replaced the assembly with a C packet copy. Native assembly, selector handling and the Windows run still need verification.

Next establish a provider-specific opt-in discovery mechanism independent of device 000A before any external call. A stock address, SYSTEM.INI string or the v0359 private protocol query alone cannot authorize probing a foreign VDD. No real VM data, replacement grabber or VDD installation in this overlay.
