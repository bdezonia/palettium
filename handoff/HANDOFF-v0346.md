# v0346 Private B800 RAM mapping

Apply over v0345. From the Watcom host run

    cd ~/dev/palettium
    make -s -f makefiles/Makefile.videoregisters private-page
    python3 tools/build_win31_vdd_raw.py --board et4k --private-guest-lab

Expect six host PASS lines and build/vdd-guest/et4k/PALGRAW.386. Do not pack or install it. Keep PALVDBG.386 unchanged.

The one-guest provider reserves a dedicated fixed 4 KiB page at VM_Init. A qualifying B8 fault copies the text image and maps this RAM at B8000h. The CPU retries the original instruction without editing the client frame. The guest high mapping and current low alias must match the expected RAM frame with access bits 7. Other guest video pages must stay closed. The assembly helpers follow the PALRET service ABI with only the B8 page selected. They are included only in the private build.

While open, serialized display capture uses the visible bytes in RAM. Before port I/O, a modification-time query for that guest, suspension or termination, the driver removes access and reconciles the page with the saved planes. At stop the driver replaces the mapping with the VMM null page, checks the replacement, closes access again and releases the allocation. Uncertain mutation or readback retains the allocation and fails the runtime. Separate test processes exercise a wrong frame and a close that leaves access enabled.

The host uses mock VMM services. The raw image has not run in Windows. This only covers the first color text page in the qualified windowed layout. Reads cannot track VGA latches, modification time reflects reconciliation, and mode transitions requiring prior read latches are unresolved. The service and grabber limitations still apply. Next qualify the B8 mapping and null-page teardown with a controlled native test before considering an installable guest build. Do not probe B800 under a competing stock VDD.
