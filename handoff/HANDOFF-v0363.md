# v0363 Refresh on activation

Apply over v0362. Keep the installed PALPM.386 and the existing v0362 PALDISP.EXE. No configuration changes or reboot.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters grab-calls

Close the old viewer and replace only A:\PALGRAB.EXE with tests/exes/PALGRAB.EXE. In a windowed Windows DOS prompt run ECHO FIRST and A:\PALDISP.EXE /SNAP. In Program Manager run A:\PALGRAB.EXE /DOS. Leave the viewer open. Alt+Tab back to the same prompt and run ECHO SECOND and A:\PALDISP.EXE /SNAP. Wait for PASS and Alt+Tab back to the viewer. It should show SECOND and capture 2. Press F5 once without a new snapshot. The count should stay at 2. Send A:\PALDISP.TXT and note whether refresh was automatic.

Native v0362 confirmed DOS text, B7D5EE1B at both ends, 8889 bytes and 25/25 GDI rows. The screenshot showed the user-entered echo and DOS version. The old stock and PALPM addresses changed across boots. Continue looking them up.

An activation or F5 posts a refresh. The viewer checks endpoint stability and compares the published ticket before any file access. A changed ticket triggers checksum retrieval, transfer, comparison and a final ticket check. Only a verified image replaces the viewer-owned copy. Rejected or incomplete transfers leave that image in place. The existing v0362 sender rewrites PALDISP.TXT, so the viewer appends the latest result. No background polling or automatic capture of unsubmitted DOS writes. The synthetic tests are still available. A host fixture with adapted callbacks and stubbed UI passed unchanged, interrupted, mismatched, renewed and duplicate refreshes. Win16 activation and rendering need the native test.
