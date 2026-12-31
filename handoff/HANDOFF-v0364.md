# v0364 Viewer refresh diagnostics

Apply over v0363. Keep PALPM.386 and the v0362 DOS sender in place.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters grab-calls

Close the old viewer and replace only A:\PALGRAB.EXE. In the real MS-DOS Prompt run A:\PALDISP.EXE /SNAP. Run A:\PALGRAB.EXE /DOS from Program Manager. Leave the PALGRAB VIEW ONLY window open. Switch to MS-DOS Prompt, run ECHO SECOND and A:\PALDISP.EXE /SNAP. Wait for PASS. Switch back to PALGRAB. Dismiss any dialog and close PALGRAB with Alt+F4 even if no dialog appeared. Return A:\PALDISP.TXT. No F5 or screenshot required.

The prior report contained only PALDISP v0362 DOS D90BD445. The sender recreates the file for every /SNAP, so it cannot establish whether the viewer ran, failed to refresh or was never reactivated. The v0362 sender version is expected. v0364 posts a refresh on activation or focus, labels the viewer, and records cumulative counts on close independently of refresh success. Stages 1-5 indicate endpoint mismatch, no published ticket, report open, report format and ticket race. Stages 11-14 indicate negotiation, discovery, read and checksum errors. A successful dialog confirms frame verification. GDI row counts are separate. A host fixture with adapted provider and stubbed UI passed recovery and duplicate checks. Native message delivery remains to be tested.
