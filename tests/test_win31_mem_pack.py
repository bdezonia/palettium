#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Memory profile fixtures: independently encoded stack ABI, not a native build."""
from pathlib import Path
import struct
import sys
import unittest
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import pack_win31_observe as p
from test_win31_observe_pack import raw_fixture
from test_vxd_probe import LE, PAGE

# Exact 386 instruction encodings, short-immediate form.
ALLOC=bytes.fromhex('9c60fc8b44242c 6a09 6a00 6a00 6a00 6a00 6a00 6a01 50'
                    ' cd2053000100 83c420 8b4c2430 8911 8944241c 619dc3')
INFO=bytes.fromhex('9c60fc8b44242c 6a00 50 cd2058000100 83c408'
                   ' 8b4c2430 8911 8944241c 619dc3')
FREE=bytes.fromhex('9c60fc8b44242c 6a00 50 cd2055000100 83c408 8944241c 619dc3')
SERVICES=ALLOC+INFO+FREE

class MemPack(unittest.TestCase):
    def test_memory_profile(self):
        raw=raw_fixture(profile=p.MEMORY,service_bytes=SERVICES)
        parts=p.components(raw,p.MEMORY)
        out=p.pack(raw,p.MEMORY)
        self.assertEqual(p.audit_packed(out,parts,p.MEMORY),6)
        start=p.u32(out,LE+0x80)
        self.assertEqual(out[start+2*PAGE+12:start+2*PAGE+20],b'PALMEM  ')
        self.assertEqual(out[start+192:start+192+len(SERVICES)],SERVICES)
        self.assertEqual(len(p.audit_memory_services(parts.payload[:parts.code_size])),3)
        with self.assertRaises(p.AuditError): p.pack(raw)
        with self.assertRaises(p.AuditError): p.pack(raw_fixture(),p.MEMORY)

    def test_corrupt_abi(self):
        for i in range(len(SERVICES)):
            bad=bytearray(SERVICES); bad[i]^=1
            with self.subTest(offset=i):
                with self.assertRaises(p.AuditError):
                    p.pack(raw_fixture(profile=p.MEMORY,service_bytes=bad),p.MEMORY)

    def test_alternate_immediate_encodings(self):
        def wide(s):
            # Expand only push immediate, and ADD ESP,imm8; test legal WASM alternatives.
            import re
            s=re.sub(b'\x6a([\x00-\x09])',lambda m:b'\x68'+m[1]+bytes(3),s)
            return re.sub(b'\x83\xc4([\x08\x20])',lambda m:b'\x81\xc4'+m[1]+bytes(3),s)
        raw=raw_fixture(profile=p.MEMORY,service_bytes=wide(SERVICES))
        p.pack(raw,p.MEMORY)
        with self.assertRaises(p.AuditError): p.audit_memory_services(SERVICES+FREE)

if __name__=='__main__': unittest.main(verbosity=2)
