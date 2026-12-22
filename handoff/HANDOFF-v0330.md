# v0330 — Switched BIOS writes

The maintainer passed v0329 host and raw link checks. Apply over v0329.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters tests/exes/video-registers-test
    ./tests/exes/video-registers-test --bios-instance
    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab

No installation. Keep the tested PALVDBG.386. The raw link includes the byte store but the selected system-only platform never uses it.

A guest-capable vm_high session can supply instance_owned under serialized VM_Critical_Init. This callback must positively establish that VMM loaded the creating generation's registered ranges and that switches remain excluded. Four registrations and the v0328 PTE pattern alone are insufficient. Only the host model currently supplies this guarantee. Sessions without the callback retain the private page rule.

The switched path checks the current handle, generation, writable low and guest aliases and inactive roster entries. It rejects descriptor tags and pins the observed frame identity across checks without locking memory. Only the guest high alias receives byte stores. The session checks every store and reads both slices again before publication. Failure may leave a partial seed in the disposable guest. No retry or fallback occurs. The loop runs only at guest initialization.

The focused model exercises both boards, all 4096 page bytes, pre-store refusal, frame replacement, VM loss and corrupted readback. It does not demonstrate preservation across real switches. Next establish the native ownership guarantee and observe registered bytes across a real switch before enabling the provider. Avoid duplicate registration on the stock VGA clone.
