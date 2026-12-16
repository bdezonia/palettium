#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
import os
from pathlib import Path
import subprocess
import tempfile
exe=Path('tests/exes/palback-dos-mock').resolve()
with tempfile.TemporaryDirectory() as d:
    report=Path(d)/'PALBACK.TXT'
    for mode,status,rc in [('pass','PASS: NATIVE VM BACKING LIFETIMES',0),
                           ('pending','FAIL / INCOMPLETE',2),
                           ('one','FAIL / INCOMPLETE',2),
                           ('epoch','INCOHERENT RESPONSE',2)]:
        r=subprocess.run([str(exe),str(report)],env={**os.environ,'PAL_BACK_MOCK':mode})
        assert r.returncode==rc and 'Result: '+status in report.read_text()
print('PASS: DOS native backing evidence gate requires concurrent guests, release and coherent epoch')
