# v0323 — DOS guest BIOS video data

The maintainer confirmed both resident guest binding PASS messages in v0322. Apply this overlay over v0322.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters tests/exes/video-registers-test
    ./tests/exes/video-registers-test --windowed-update

Look for both guest BIOS video data PASS lines. The VGA case supplies a shared page and expects zero stores. ET4000AX corrupts the ninth write and expects an unpublished guest. Successful launches check all 4096 bytes against a page with only the two video slices updated. Builds and tests are left to the maintainer.

The serialized VM_Critical_Init path accepts either the existing guest_bios provider or a vm_high resolver. With vm_high it checks the creating generation and each registered VM's high mapping. The destination page must be present, writable and physically distinct from every other registered page zero. It merges the seed bytes into ten aligned words of four bytes each, verifies each store, then reads back 0040:0049–0066 and 0040:0084–008A for comparison with the qualified seed. A failed write can leave bytes in the disposable guest. The session vetoes initialization before publishing the image. Guest video initialization uses the guest high mapping even when the system VM is current.

The native resolver pal_win31_v86_vm_high reads the VMCB high alias under the platform's live-roster contract. The host test supplies modeled addresses and page tables. The installed v0309 PALVDBG.386 is still the system-only reference. Next qualify high-alias access and page separation at real VM_Critical_Init with a read-only diagnostic before enabling guest writes in a native configuration.
