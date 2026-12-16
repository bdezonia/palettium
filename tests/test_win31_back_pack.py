#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
from pathlib import Path
import sys
import unittest
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import pack_win31_observe as p
from test_win31_observe_pack import raw_fixture
from test_win31_mem_pack import SERVICES
from test_vxd_probe import LE,PAGE

class BackPack(unittest.TestCase):
    def test_profile(self):
        raw=raw_fixture(profile=p.BACKING,service_bytes=SERVICES)
        parts=p.components(raw,p.BACKING)
        out=p.pack(raw,p.BACKING)
        self.assertEqual(p.audit_packed(out,parts,p.BACKING),6)
        start=p.u32(out,LE+0x80)
        self.assertEqual(out[start+2*PAGE+12:start+2*PAGE+20],b'PALBACK ')
        self.assertEqual(out[start+2*PAGE+56:start+2*PAGE+56+p.BACKING.state],bytes(3544))
        for profile in (p.OBSERVER,p.MEMORY):
            with self.assertRaises(p.AuditError): p.pack(raw,profile)
        bad=bytearray(raw)
        bad[p.u32(raw,LE+0x80)+192+7]^=1
        with self.assertRaises(p.AuditError): p.pack(bad,p.BACKING)
        bad=bytearray(raw)
        bad[p.u32(raw,LE+0x80)+2*PAGE+56+3543]^=1
        with self.assertRaises(p.AuditError): p.pack(bad,p.BACKING)
if __name__=='__main__': unittest.main(verbosity=2)
