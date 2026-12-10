#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Mocked DOS interrupt/report behavior; not a real Windows boot."""
import os
from pathlib import Path
import subprocess
import tempfile

EXE = Path('tests/exes/vmm-query-mock').resolve()
with tempfile.TemporaryDirectory() as temp:
    report = Path(temp) / 'PALVMM.TXT'
    for mode, rc, expected in (
            ('outside', 2, 'NOT WINDOWS 3.1x ENHANCED MODE'),
            ('missing', 2, 'NO RESPONSE'),
            ('incomplete', 1, 'SEQUENCE INCOMPLETE'),
            ('bad', 1, 'INVALID FIELDS'),
            ('other', 0, 'PASS: QUALIFIED NATIVE LIFECYCLE'),
            ('pass', 0, 'PASS: QUALIFIED NATIVE LIFECYCLE')):
        report.write_text('stale report')
        p = subprocess.run([str(EXE)], cwd=temp,
                           env=dict(os.environ, PAL_Q_MOCK=mode),
                           capture_output=True, text=True)
        assert p.returncode == rc, (mode, p)
        data = report.read_text()
        assert expected in data and 'stale report' not in data, data
        if mode == 'other':
            assert 'This is recorded guest: no' in data
        if mode == 'pass':
            assert 'This is recorded guest: yes' in data
            assert 'Qualified sequence: yes' in data
        if mode == 'outside':
            assert 'Reply AX=' not in data
print('PASS: DOS report replacement, guarded query and result decoding')
