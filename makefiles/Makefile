CC = cc
CFLAGS = -std=c89 -O2 -Wall -Wextra -Werror -Iinclude -Ihardware/sim_bank

# Run from the repository root: make -f makefiles/Makefile test-all
# Source and output paths remain repository-relative.
.PHONY: all test test-all native-all native-list check-all clean
all: tests/exes/raster-test tests/exes/banked-test tests/exes/blit-test tests/exes/win16-guard tests/exes/hardware-test tests/exes/format-test tests/exes/hardware-format-test
tests/exes/raster-test: common/rgfx.c tests/test_raster.c include/rgfx.h | tests/exes
	$(CC) $(CFLAGS) common/rgfx.c tests/test_raster.c -o $@
tests/exes/banked-test: common/rgfx.c hardware/sim_bank/sim_bank.c tests/test_banked.c include/rgfx.h hardware/sim_bank/sim_bank.h | tests/exes
	$(CC) $(CFLAGS) common/rgfx.c hardware/sim_bank/sim_bank.c tests/test_banked.c -o $@
tests/exes/blit-test: common/rgfx.c hardware/sim_bank/sim_bank.c tests/test_blit.c include/rgfx.h hardware/sim_bank/sim_bank.h | tests/exes
	$(CC) $(CFLAGS) common/rgfx.c hardware/sim_bank/sim_bank.c tests/test_blit.c -o $@
tests/exes/vxd-probe-test: windows/win31/vxd/palprobe.c windows/win31/vxd/palsys.c tests/test_vxd_probe.c | tests/exes
	$(CC) $(CFLAGS) $^ -o $@
tests/exes/vxd-life-test: windows/win31/vxd/pallife.c tests/test_vxd_life.c windows/win31/vxd/pallife.h | tests/exes
	$(CC) $(CFLAGS) windows/win31/vxd/pallife.c tests/test_vxd_life.c -o $@
tests/exes/video-owner-test: common/rg_video_owner.c tests/test_video_owner.c hardware/sim_bank/sim_bank.c include/rg_video_owner.h hardware/sim_bank/sim_bank.h | tests/exes
	$(CC) $(CFLAGS) common/rg_video_owner.c tests/test_video_owner.c hardware/sim_bank/sim_bank.c -o $@
QUERY_SRC = windows/win31/vxd/palquery.c windows/win31/vxd/pallife.c
QUERY_HDR = windows/win31/vxd/palquery.h windows/win31/vxd/pallife.h
tests/exes/vxd-query-test: $(QUERY_SRC) $(QUERY_HDR) tests/test_vxd_query.c | tests/exes
	$(CC) $(CFLAGS) $(QUERY_SRC) tests/test_vxd_query.c -o $@
tests/exes/vmm-query-mock: $(QUERY_SRC) $(QUERY_HDR) dos/palvmm.c tests/test_vmm_query_mock.c tests/dos_stubs/dos.h | tests/exes
	$(CC) $(CFLAGS) -Itests/dos_stubs $(QUERY_SRC) dos/palvmm.c tests/test_vmm_query_mock.c -o $@
test: all tests/exes/win16-probe-host-test tests/exes/vxd-query-test tests/exes/vmm-query-mock tests/exes/vxd-probe-test tests/exes/vxd-life-test tests/exes/video-owner-test
	./tests/exes/video-owner-test
	./tests/exes/vxd-probe-test
	./tests/exes/vxd-life-test
	./tests/exes/vxd-query-test
	python3 tests/test_vmm_query.py
	python3 tests/test_vxd_probe.py
	python3 tests/test_win31_marker_pack.py
	python3 tests/test_win31_query_pack.py
	./tests/exes/raster-test
	./tests/exes/banked-test
	./tests/exes/blit-test
	./tests/exes/win16-guard
	./tests/exes/win16-probe-host-test
	./tests/exes/hardware-test
	./tests/exes/format-test
	./tests/exes/hardware-format-test
	python3 tests/test_build_maintenance.py
	python3 tests/test_native_all.py
	python3 tests/test_win31_importcheck.py
	python3 tests/test_win31_segments.py
	python3 tests/test_win31_resource_audit.py
	python3 tests/test_win31_original_resources.py
	python3 tests/test_win31_complete_build.py
	$(MAKE) -f makefiles/Makefile.gdiinfo test
	$(MAKE) -f makefiles/Makefile.win31diag test
	$(MAKE) -f makefiles/Makefile.win31enh test
	$(MAKE) -f makefiles/Makefile.win31load test
	$(MAKE) -f makefiles/Makefile.win31trial test
	$(MAKE) -f makefiles/Makefile.win31boottrace test
	$(MAKE) -f makefiles/Makefile.win31text test
	$(MAKE) -f makefiles/Makefile.cursor test
	$(MAKE) -f makefiles/Makefile.win31cursor test
# The main test target retains its existing subset. The complete suite
# runs every other standalone regression makefile sequentially, avoiding
# duplicate concurrent writes to shared test executables.
CORE_SUBTESTS = gdiinfo win31diag win31enh win31load win31trial \
                win31boottrace win31text cursor win31cursor
CORE_MAKEFILES = $(addprefix makefiles/Makefile.,$(CORE_SUBTESTS))
EXTRA_MAKEFILES = $(filter-out $(CORE_MAKEFILES),$(sort $(wildcard makefiles/Makefile.*)))
test-all: test
	+@set -e; for mf in $(EXTRA_MAKEFILES); do \
	    $(MAKE) -f "$$mf" test; \
	done
	@echo "PASS: main and all standalone host regression targets"

# Native build matrix delegates to the existing audited Watcom recipes.
# check-all intentionally runs host and native sequentially, even with -j.
native-all:
	python3 tools/build_native_all.py

native-list:
	python3 tools/build_native_all.py --list

check-all:
	+$(MAKE) -f makefiles/Makefile test-all
	+$(MAKE) -f makefiles/Makefile native-all

# This is the project-wide clean, not merely the original seven raster tests.
# All Makefile.* host binaries and the Win16 staging objects live under
# tests/exes; DOS outputs live under build/. Older Win16 probe scripts run
# in windows/win31 and emit intermediate OBJ files alongside their sources.
# Never delete checked-in Win16 linker recipes (for example PALPROBE.LNK).
clean:
	rm -rf tests/exes build
	rm -f windows/win31/*.obj windows/win31/*.OBJ \
	      windows/win31/*.o windows/win31/*.O \
	      windows/win31/*.dll windows/win31/*.DLL \
	      windows/win31/*.exe windows/win31/*.EXE \
	      windows/win31/*.drv windows/win31/*.DRV \
	      windows/win31/*.map windows/win31/*.MAP \
	      windows/win31/*.err windows/win31/*.ERR \
	      windows/win31/*.EXP windows/win31/*.exp \
	      windows/win31/*.EXPORTS.txt \
	      ./*.obj ./*.OBJ ./*.o ./*.O ./*.map ./*.MAP

tests/exes/win16-guard: common/rgfx.c tests/test_win16_geometry.c include/rgfx.h | tests/exes
	$(CC) $(CFLAGS) common/rgfx.c tests/test_win16_geometry.c -o $@

# Compile the real historical Win16 DLL source under host syntax shims.
# This checks source and probe logic, not the segmented ABI or NE linker.
tests/exes/win16-probe-host-test: windows/win31/palprobe.c tests/test_win16_probe.c include/rgfx.h tests/win16_stubs/windows.h tests/win16_stubs/driver_syntax.h | tests/exes
	$(CC) $(CFLAGS) -Itests/win16_stubs -include tests/win16_stubs/driver_syntax.h windows/win31/palprobe.c tests/test_win16_probe.c -o $@
tests/exes/hardware-test: common/rgfx.c common/rg_hardware.c hardware/sim_bank/sim_bank.c tests/test_hardware.c include/rgfx.h include/rg_hardware.h hardware/sim_bank/sim_bank.h | tests/exes
	$(CC) $(CFLAGS) common/rgfx.c common/rg_hardware.c hardware/sim_bank/sim_bank.c tests/test_hardware.c -o $@

tests/exes/format-test: common/rgfx.c hardware/sim_bank/sim_bank.c tests/test_formats_unified.c include/rgfx.h hardware/sim_bank/sim_bank.h | tests/exes
	$(CC) $(CFLAGS) common/rgfx.c hardware/sim_bank/sim_bank.c tests/test_formats_unified.c -o $@

tests/exes/hardware-format-test: common/rgfx.c common/rg_hardware.c tests/test_hardware_formats.c | tests/exes
	$(CC) $(CFLAGS) common/rgfx.c common/rg_hardware.c tests/test_hardware_formats.c -o $@

tests/exes:
	mkdir -p $@
