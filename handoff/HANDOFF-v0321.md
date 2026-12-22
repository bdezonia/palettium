# v0321 — recover detached DOS guest video pages

The maintainer's v0320 Windows 3.1 report recorded Ticket=1 Stage=3 ShortFirst=1 LongAfter=1. The 5 ms callback preceded the 40 ms callback and the shell acknowledged delivery. The boot log recorded VGA.DRV loading.

A failed release at Destroy_VM used to leave a detached record pending indefinitely in the VDD session. With one slot every later Create_VM was vetoed. A new create now retries each pending release once through the storage allocator. The session checks lease identity and excludes handles shared with the system or another guest. Another failure leaves the record reserved. An empty slot can still serve a new VM. A successful release permits fresh allocation and a new VM generation.

Apply over v0320. Run on the Linux host

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters tests/exes/video-registers-test
    ./tests/exes/video-registers-test --windowed-update

Look for the detached DOS video pages PASS twice, once per board. The fixture forces failures at destruction and the next launch, then checks recovery, stale references and balanced frees. This is a host fault-injection test. Keep the tested v0309 PALVDBG.386 baseline. The selected Windows platform is still system-only.

Next connect the board-specific private guest binding to the resident session. The existing host fixture supplies guest preparation and timing refresh. Native guest startup also needs qualified BIOS data and lifecycle scope.
