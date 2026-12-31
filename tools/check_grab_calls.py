#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check actual Watcom Win16 viewer exports against v0352 retail RETF sizes."""
from pathlib import Path
import sys
import tempfile
import subprocess
from win31_grab_abi import read_ne, inspect


def check(path):
    _, exports, segments = read_ne(Path(path).read_bytes())
    expected = {'PAINTSCREEN': 4, 'UPDATESCREEN': 10, 'GETDISPLAYUPD': 10}
    with tempfile.TemporaryDirectory() as tmp:
        for name, seg, off in exports.values():
            key = name.strip('_')
            if key not in expected:
                continue
            code = Path(tmp)/str(seg)
            code.write_bytes(segments[seg])
            detail, _ = inspect(code, off)
            print(name, detail)
            if 'partial' in detail or detail.split()[0] != 'pop='+str(expected[key]):
                raise ValueError('unverified far return for '+name)
            del expected[key]
    if expected:
        raise ValueError('missing viewer exports: '+', '.join(sorted(expected)))
    print('PASS: Win16 viewer far returns match 4/10/10 bytes')


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit('usage: python3 tools/check_grab_calls.py tests/exes/PALGRAB.EXE')
    try:
        check(sys.argv[1])
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        sys.exit('FAIL: '+str(exc))
