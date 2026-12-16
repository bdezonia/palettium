# Original Win16 ABI probe. Run from this directory with Open Watcom configured.
# Use the same canonical recipe as the repository-wide native-all target.
# PALPROBE.LNK is retained as a historical recipe, not used for the build.
.PHONY: all clean
all: PALPROBE.DLL
PALPROBE.DLL: palprobe.c ../../include/rgfx.h build-win16.sh
	sh build-win16.sh
clean:
	rm -f PALPROBE.OBJ palprobe.obj PALPROBE.DLL PALPROBE.MAP PALPROBE.EXPORTS.txt
