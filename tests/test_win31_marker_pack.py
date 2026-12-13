#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check original one-object packer; no foreign driver inputs."""
import struct
import sys
import tempfile
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import pack_win31_marker as pack
from test_vxd_probe import marker_fixture, query_fixture

class PackTest(unittest.TestCase):
    def test_layout_and_identity(self):
        old=marker_fixture()
        code=pack.marker_code(old)
        new=pack.pack(old)
        self.assertEqual(pack.audit_packed(new),code)
        self.assertEqual(new,pack.pack(old))
        le=struct.unpack_from('<I',new,0x3c)[0]
        get=lambda field:struct.unpack_from('<I',new,le+field)[0]
        self.assertEqual(get(0x80),512)
        self.assertEqual(get(0x14),1)
        self.assertEqual(get(0x84),1)
        self.assertEqual(get(0x44),1)
        self.assertEqual(new[512:512+len(code)],code)
        self.assertEqual(get(0x2c),len(code)+56)
        self.assertEqual(new[512+len(code)+12:512+len(code)+20],b'PALCOMP ')
        # The only loader write resolves the pointer at DDB+24 to
        # object 1, offset zero (base may be any runtime address).
        fix=le+get(0x6c)
        self.assertEqual(struct.unpack_from('<BBHBH',new,fix),
                         (7,0,len(code)+24,1,0))

    def test_mutations(self):
        b=pack.pack(marker_fixture())
        le=0x80
        h=lambda field:struct.unpack_from('<I',b,le+field)[0]
        for pos in [0,2,0x3c,le+0x10,le+0x14,le+0x28,le+0x2c,
                    le+0x30,le+0x38,le+0x44,le+0x80,le+0x84,
                    le+h(0x40)+4,le+h(0x40)+8,le+h(0x48)+2,
                    le+h(0x58)+1,le+h(0x5c)+4,le+h(0x68)+4,
                    le+h(0x6c)+2,512,512+120+12,512+120+24,
                    len(b)-2]:
            with self.subTest(pos=pos):
                bad=bytearray(b); bad[pos]^=1
                with self.assertRaises((pack.AuditError,struct.error)):
                    pack.audit_packed(bytes(bad))

    def test_refuse_foreign_or_bad_inputs_and_stale(self):
        for b in [b'',query_fixture(),marker_fixture()[:100]]:
            with self.assertRaises((pack.AuditError,struct.error)):
                pack.pack(b)
        with tempfile.TemporaryDirectory() as tmp:
            inp=Path(tmp)/'PALMARK.386'; out=Path(tmp)/'PALCOMP.386'
            inp.write_bytes(marker_fixture())
            cmd=[sys.executable,str(ROOT/'tools/pack_win31_marker.py'),str(inp),str(out)]
            r=subprocess.run(cmd,capture_output=True)
            self.assertEqual(r.returncode,0,r.stderr)
            self.assertEqual(out.read_bytes(),pack.pack(inp.read_bytes()))
            inp.write_bytes(b'MZ')
            r=subprocess.run(cmd,capture_output=True)
            self.assertNotEqual(r.returncode,0)
            self.assertFalse(out.exists())

if __name__=='__main__':
    unittest.main(verbosity=2)
