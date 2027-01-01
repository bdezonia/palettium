# v0367 Case-insensitive WATCH output
Apply over v0366. The native run delivered and painted 25/25 background changes. Lowercase output explains markers=0. The report does not store the actual lines. PALGRAB now checks both standalone output lines using ASCII case folding. The v0366 PALDISP sender and marker numbers stay unchanged.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters grab-calls

Replace only A:\PALGRAB.EXE from tests/exes/PALGRAB.EXE. No separate VM rerun needed. The next WATCH run can use either case. See HANDOFF-v0366.md for the test sequence.
