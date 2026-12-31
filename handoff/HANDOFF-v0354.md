# v0354 Shared Win16 returns

Apply over v0353. The viewer binary is unchanged. From the source root run

    python3 tools/check_grab_calls.py tests/exes/PALGRAB.EXE

If rebuilding, use make -f makefiles/Makefile.videoregisters grab-calls instead. On PASS continue the v0353 viewer test. On failure keep the EXE and report the output. No driver changes.

The v0353 checker could not resolve UpdateScreen on the user's Watcom build. The initial decode begins at the export and omitted shared code at earlier offsets. The new checker decodes missing direct branch targets within the segment and reports unresolved locations. The exact cause on the user binary remains unconfirmed. The required return sizes remain 4/10/10. Run python3 tests/test_grab_returns.py for focused regression coverage.
