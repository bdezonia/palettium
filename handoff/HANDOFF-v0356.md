# v0356 Private PM frame transfer

Apply over v0355. The v0355 Windows viewer passed. Keep PALRET, PALVDBG.386 and VGA.3GR unchanged.

    cd ~/dev/palettium
    make -s -f makefiles/Makefile.videoregisters private-page
    python3 tools/build_win31_vdd_raw.py --board et4k --private-guest-lab

Do not install build/vdd-guest/et4k/PALGRAW.386. No VM run.

The private guest configuration now checks the current system VM and roster during PM requests with a guest. The system-only policy remains separate. The PM client frame supplies EBX as the guest handle. The VMM callback itself still runs for the system VM.

Private lab only. Never issue these requests against a stock VDD. No Win16 client or provider authentication yet. This interface is for trusted lab callers only.

* EAX 50470101h, EBX guest, ECX/EDX/EDI zero, ESI zero for a sent frame or one for a repaint. CF clear returns EAX 50470100h, ECX generation, EDX ticket, ESI byte count. EBX preserved.
* EAX 50470102h, EBX guest, ECX generation, EDX ticket, ESI 24-byte aligned byte offset, EDI zero. CF clear returns up to 24 bytes little endian in EAX EBX ECX EDX ESI EDI, zero padded. Restore the input tuple before every read.
* CF set means unavailable. Discard any partial copy. Each read checks the generation and ticket. Reading never completes the display post. No client pointers or VM backing addresses cross the boundary.

The host exercises the native dispatch path for the two private platforms, including stale reads and invalid offsets. This small register transport establishes correctness. A full 8889-byte frame would require 371 data calls. Do not enable polling with this mechanism. Next validate complete assembly, refusal mid-transfer and matched provider selection, then design a bounded bulk path before measuring native performance.
