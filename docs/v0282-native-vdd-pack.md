# v0282 — native raw VDD audit and compatibility packing

The user successfully built the v0281 ET4000AX/1 MiB with Open Watcom
2.0 beta. The supplied actual PALVRAW.386 and PALVRAW.MAP agree. All
four memory providers have Watcom's trailing-underscore symbol names;
disassembly confirms the register arguments. No additional runtime
library was needed. Evidence and input hashes:
[actual audit](../handoff/evidence/v0282-native-raw-pack.txt).

## Real layout and packing

| Object | Virtual size | File pages | Raw flags |
|---|---:|---:|---:|
| CODE | 73,936 | 19 | 2245h |
| BSS | 7,612 | 0 | 2043h |
| _LDATA | 164 | 1 | 2243h |

The raw virtual and file placements differ because the second object
has no physical file pages. The replacement-specific packer checks
the actual map's object/segment boundaries, one explicit board
binding, 000Ah VDD ID, SDK 030Ah, sole ordinal-one DDB export and
the original control/PM/service-table relocations. Each of the 14
public entries is matched to its real linker-map symbol; actual
native callback and ring-0 thunk machine code and relative dispatch
targets are checked. The 0Dh terminal placeholder must be present
and point to the exact explicit diagnostic message.

It reuses the already native-tested probe LE compatibility envelope
but generalizes the shared header bound and internal target encoding.
It preserves the original object-relative layout, materializing the
entire BSS and alignment padding (8192 zero bytes) between the
code and DDB. It flattens the original 3 objects to one 22-page
permanent resident object, with VDD ID 000Ah unchanged, the original
DDB name/order/PM/service table intact, file length updated, sole
ordinal-one DDB export with flags 03h, and all disk pages sector
aligned and flagged preloaded. The original code is unchanged
except for rebased internal pointer operands. Relative calls have
already been resolved by Watcom and remain byte-identical.
The original raw record table contains 176 absolute 32-bit source
relocations (122 code->code, 36 code->BSS, one code->LDATA,
16 LDATA->code, one LDATA->LDATA). All are retained; 77 targets
exceed FFFFh after flattening and use the documented wide target
flag (IBM LX Object Module Format, section 3.13,
https://www.os2site.com/sw/dev/info/lxomf.pdf). The actual canonical
record walk matched the original per-object loader model byte for
byte at a nonzero base. No extra OEM binaries are packer inputs.

Output PALVLAB.386 (88,274 bytes) is a **lab candidate, not a supported
VDD**, requiring the exact system-only ET4000AX profile. This is the
first emitted replacement image, not another isolated probe.
All prior small packer profiles remain intact. The output's exact
native link byte checks are deliberately conservative; a different
compiler/layout is not accepted automatically. VGA has a synthetic
shape fixture and shared packer, but no actual raw VGA link supplied
yet. The larger image, wide target fixups, and assigned device ID
have not been exercised by the Win3.1 loader.

## Reproduce and perform one disposable first system boot

From the v0282-applied repo, using the supplied original raw link
and map in their existing build directory:

    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab

Output: build/vdd-raw/et4k/PALVLAB.386. If using the exact provided
prepacked image, no Watcom rebuild is needed. NEVER install
PALVRAW.386 (the raw, unconverted input).

1. Use a disposable snapshot of a single-CPU Windows 3.1 VM,
   ET4000AX exactly 1 MiB; clean DOS 80x25 color text on cold boot.
   Do not use a production VM. Use Windows Setup to select the
   standard VGA display driver/grabber configuration first, and
   confirm it starts with its existing VDD. The existing Palettium
   256-color Enhanced display adapter deliberately permits only
   512 KiB and the old OEM VDD/grabber (4402); do not rename the new
   VDD to spoof that gate. Stock VGA/stock grabber are only a
   temporary boot client, not a claimed matched implementation.
2. Back up SYSTEM.INI and the snapshot. Remove diagnostic PAL*.386
   device lines and any earlier diagnostic-only EMMExclude entry;
   no D000 reservation. Keep the otherwise working clean configuration.
3. Copy PALVLAB.386 to C:\WINDOWS\SYSTEM. In existing [386Enh],
   REPLACE the display= line (do not add a second VDD or device=):
       display=PALVLAB.386
   Leave the stock [boot] VGA driver/grabber settings unchanged.
4. Cold boot to DOS. Run WIN /3 /B. Watch for splash, desktop,
   startup error or an unsupported-service diagnostic. If the
   desktop appears, do not open DOS apps/windows, change modes or
   run stress tests. Attempt normal Windows exit to DOS; report
   screen restoration and exact messages/BOOTLOG.TXT if present.
   If a hang or unexpected screen/error occurs, do not keep
   retrying; restore the snapshot, preserving the observation.

The initial boot may stop before a desktop, including a deliberate
fatal unsupported service or display/grabber incompatibility.
Native loader acceptance, initialization order, normal PM access,
BDA/physical scope and shutdown must be distinguished from actual
desktop readiness. No claim of functioning guest switching or
matched Windows PM interface. Next remove the real blocker rather
than adding new isolated probes: either loader/early-init issues,
or the shared matched PM/display/grabber service work. No OEM gate
bypass and no repeat D000 tests.
