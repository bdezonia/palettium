#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
import os
from pathlib import Path
import subprocess
import tempfile
exe=Path('tests/exes/palmem-dos-mock').resolve()
with tempfile.TemporaryDirectory() as d:
    report=Path(d)/'PALMEM.TXT'
    for mode,status,rc in [('pass','PASS: NATIVE PRIVATE PAGE BACKING',0),
                           ('fail','FAIL: NATIVE PRIVATE PAGE BACKING',2),
                           ('wrong','NO RESPONSE / WRONG VERSION',2)]:
        r=subprocess.run([str(exe),str(report)],env={**os.environ,'PAL_MEM_MOCK':mode})
        assert r.returncode==rc and 'Result: '+status in report.read_text()
print('PASS: DOS file report, rejects wrong version and incomplete retirement')
