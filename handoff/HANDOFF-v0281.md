# v0281 — native resident memory ABI correction

Actual v0280 Watcom raw ET4K build reached WLINK but failed E2028 on
memcmp_, memset_, memcpy_. The local memory provider was already linked,
but defined without the same string.h declarations and with the -ecc
default calling convention. The observed suffix is Watcom's register
calling convention. Use string.h and explicitly __watcall on all four
32-bit Watcom memory definitions; native assembly bridge flags remain
-ecc. No default libraries or DOS/user-mode runtime added.

Host memory tests and GNU graph audit pass, including a synthetic
header-decorated symbol test that fails if the provider omits the
callers' declarations. This is not proof of the native OMF register ABI.
Repeat the same raw build on the user's actual Watcom installation:
  python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab
Send build/vdd-raw/et4k/PALVRAW.386 and PALVRAW.MAP, or new errors.
DO NOT INSTALL. v0280 roadmap is unchanged. No Windows configuration
change or D000 upper-memory probe.
