#!/usr/bin/env python3
import pathlib
import sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'tools'))
from check_win31_segments import inspect_map

BASE = '''_TEXT CODE AUTO 0001:0000 0000fb92
PALDIAG_TEXT CODE AUTO 0002:0000 00000a91
PALHOOK_CODE CODE AUTO 0002:0a92 000001d7
_DATA DATA DGROUP 0003:0000 00005f54
'''
assert inspect_map(BASE, True, True) == (1, {1: 64402, 2: 3177})
assert inspect_map('_TEXT CODE AUTO 0001:0000 00010000\n') == (1, {1: 65536})
for bad in [BASE.replace('0000fb92', '00010001'),
            BASE.replace('0002:0a92', '0002:0a90'),
            BASE.replace('0002:0000', '0001:0000'),
            BASE.replace('PALDIAG_TEXT', 'OTHER_TEXT'),
            BASE.replace('PALHOOK_CODE', 'OTHER_CODE'),
            BASE.replace('0002:0a92', '0002:ff00'),
            BASE.replace('_TEXT CODE', 'BAD CODE', 1),
            BASE + '_TEXT CODE AUTO 0004:0000 00000001\n']:
    try:
        inspect_map(bad, True, True)
    except ValueError:
        pass
    else:
        raise AssertionError(bad)
print('PASS: Win16 map audit: physical extents, alignment, limit and placement')

# Cold lifecycle section can share a secondary physical segment or have its own.
for extra, expected in [("PALINIT_TEXT CODE AUTO 0002:0c6a 00001000\n", {1:64402,2:7274}),
                        ("PALINIT_TEXT CODE AUTO 0004:0000 00001000\n", {1:64402,2:3177,4:4096})]:
    assert inspect_map(BASE+extra,True,True,True)==(1,expected)
for bad in [BASE, BASE+"PALINIT_TEXT CODE AUTO 0001:fb92 00000010\n",
            BASE+"PALINIT_TEXT CODE AUTO 0002:0000 00000010\n"]:
    try:
        inspect_map(bad,True,True,True)
    except ValueError:
        pass
    else:
        raise AssertionError(bad)
print('PASS: required cold lifecycle section outside primary with valid extents')

# Large model is deliberately independent of physical placement of _TEXT.
# The linker can pack several modules into each segment, or allocate more
# segments when they grow. Require a reserve on EVERY physical code segment.
LARGE = '''_TEXT CODE AUTO 0001:0000 00000100
rgfx_TEXT CODE AUTO 0001:0100 00003000
rg_gdi_blit_TEXT CODE AUTO 0001:3100 00007000
palddi_TEXT CODE AUTO 0002:0000 00009000
PALHOOK_CODE CODE AUTO 0002:9000 000001d7
pal_objects_TEXT CODE AUTO 0003:0000 00002000
_DATA DATA DGROUP 0004:0000 00006100
'''
assert inspect_map(LARGE, require_hook=True, large_model=True, min_free=8192) == (
    None, {1:0xa100, 2:0x91d7, 3:0x2000})
assert inspect_map(LARGE.replace('_TEXT CODE AUTO 0001:0000 00000100\n', ''),
                   large_model=True)[0] is None
for bad in [
        BASE,
        LARGE.replace('rgfx_TEXT', 'RG_OTHER_TEXT'),
        LARGE.replace('palddi_TEXT', 'PAL_OTHER_TEXT'),
        LARGE.replace('PALHOOK_CODE', 'OTHER_CODE'),
        LARGE.replace('0002:0000 00009000', '0002:0000 00010001'),
        LARGE.replace('0002:9000', '0002:8fff'),
        LARGE.replace('0003:0000 00002000', '0003:0000 0000e001'),
        LARGE.replace('0001:3100 00007000', '0001:3100 0000b000'),
        LARGE.replace('0002:9000 000001d7', '0002:9000 00005001'),
        'rgfx_TEXT CODE AUTO 0001:0000 00001000\npalddi_TEXT CODE AUTO 0001:1000 00001000\nPALHOOK_CODE CODE AUTO 0001:2000 00001000\n',
        ]:
    try:
        inspect_map(bad, require_hook=True, large_model=True, min_free=8192)
    except ValueError:
        pass
    else:
        raise AssertionError(bad)
for invalid in [-1,65536]:
    try:
        inspect_map(LARGE, large_model=True, min_free=invalid)
    except ValueError:
        pass
    else:
        raise AssertionError(invalid)
assert inspect_map(LARGE.replace('0003:0000 00002000', '0003:0000 0000e000'),
                   large_model=True, min_free=8192)[1][3] == 57344
print('PASS: large-code model module packing and mandatory headroom on every physical segment')
