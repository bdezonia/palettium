#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Independent fixture encodings, not an executable native Watcom build."""
import unittest
import re
from test_win31_mem_pack import SERVICES
from test_win31_observe_pack import raw_fixture
import pack_win31_observe as p

RESERVE=bytes.fromhex('9c60fc 6808040000 6800100000 cd20a8000100 83c408 8944241c 619dc3')
NUL=bytes.fromhex('9c60fc cd206a000100 8944241c 619dc3')
MAP=bytes.fromhex('9c60fc 8b442428 8b4c242c 8b542430 6a00 6a00 6a01 525150 cd205d000100 83c418 8944241c 619dc3')
PTE=bytes.fromhex('9c60fc 8b5c2428 8b44242c 85db 7405 034304 7218 c1e80c 8b4c2430 6a00 51 6a01 50 cd2061000100 83c410 eb02 31c0 8944241c 619dc3')
CODE=RESERVE+NUL+MAP+PTE

class TestMappingPack(unittest.TestCase):
    def test_mapping(self):
        for code in (CODE, CODE.replace(b'\x31\xc0',b'\x33\xc0')):
            raw=raw_fixture(profile=p.MAPPING,service_bytes=SERVICES+code)
            parts=p.components(raw,p.MAPPING)
            self.assertEqual(p.audit_packed(p.pack(raw,p.MAPPING),parts,p.MAPPING),6)
    def test_corruption(self):
        for i in range(len(CODE)):
            bad=bytearray(CODE); bad[i]^=1
            # xor reg-reg direction flip is semantically identical but
            # not produced by mutating one bit of opcode 31 to 33.
            with self.subTest(i=i), self.assertRaises(p.AuditError):
                p.pack(raw_fixture(profile=p.MAPPING,service_bytes=SERVICES+bad),p.MAPPING)
    def test_wide(self):
        def wide(code):
            code=re.sub(b'\x6a([\x00-\x01])',lambda m:b'\x68'+m[1]+bytes(3),code)
            return re.sub(b'\x83\xc4([\x08\x10\x18])',lambda m:b'\x81\xc4'+m[1]+bytes(3),code)
        code=wide(RESERVE)+NUL+wide(MAP)+wide(PTE.replace(b'\x72\x18',b'\x72\x21'))
        p.pack(raw_fixture(profile=p.MAPPING,service_bytes=SERVICES+code),p.MAPPING)

if __name__=='__main__': unittest.main(verbosity=2)
