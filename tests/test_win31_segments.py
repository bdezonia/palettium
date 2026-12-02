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
