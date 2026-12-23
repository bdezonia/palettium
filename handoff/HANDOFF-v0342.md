# v0342 Private guest system clock

Apply over v0341. Run from the Watcom host

    cd ~/dev/palettium
    python3 tests/test_vdd_link_graph.py --clock-only
    python3 tools/build_win31_vdd_raw.py --board et4k --private-guest-lab

Expect two PASS lines and build/vdd-guest/et4k/PALGRAW.386. Do not pack or install this raw image. Keep PALVDBG.386 unchanged.

The guest-only clock calls VMM 0001h service 00CFh, Get_Last_Updated_System_Time. The cached system tick is suitable for asynchronous timestamps. Multiple writes in one tick can share a timestamp. The wrapper saves EAX in the pushad result slot and preserves the other registers and flags. The GNU check validates the instruction bytes and the C symbol reference for both boards. It does not execute the VMM call or validate Watcom output.

References for the service ordinal and EAX result are [RBIL, VMM services](https://fd.lod.bz/rbil/interrup/windows/20_vx0001.html) and [Writing Windows Device Drivers, Appendix F, p.310](https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf#page=321).

Next address V86 fault provenance. See v0340. System desktop modification time, native guest instruction retirement, message mode and matched grabber remain unsupported. Confirm index-only write semantics against retail behavior before relying on idle detection.
