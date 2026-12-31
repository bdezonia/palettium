#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Independent raw LE fixtures for the retirement probe, not executable."""
import unittest
import struct
from test_win31_mem_pack import SERVICES
from test_win31_observe_pack import raw_fixture
import pack_win31_observe as p

QUERY=bytes.fromhex('9c60fc 8b442428 8b4c242c 6a00 5150 cd2074000100 83c40c 8944241c 619dc3')
ASSIGN=bytes.fromhex('9c60fc 6a00 6a00 6a01 68d0000000 cd2072000100 83c410 8944241c 619dc3')
CURRENT=bytes.fromhex('9c60fc cd2001000100 895c241c 619dc3')
PTE=bytes.fromhex('9c60fc 8b442428 c1e80c 8b4c242c 6a00 51 6a01 50 cd2061000100 83c410 8944241c 619dc3')
MAP=bytes.fromhex('9c60fc 8b442428 8b4c242c 6a00 6a00 6a01 68d0000000 5150 cd205d000100 83c418 8944241c 619dc3')
CLOSE=bytes.fromhex('9c60fc 8b5c2428 6a00 6a07 6a00 6af8 6a01 68d0000000 53 cd2060000100 83c41c 8944241c 619dc3')
NUL=bytes.fromhex('9c60fc cd206a000100 8944241c 619dc3')
REENTRY=bytes.fromhex('9c60fc cd2006000100 894c241c 619dc3')
DEBUG=bytes.fromhex('9c60fc cd20c1000100 0f95c0 0fb6c0 8944241c 619dc3')
CLOCK=bytes.fromhex('9c60fc cd20cf000100 8944241c 619dc3')
SHIMS=QUERY+ASSIGN+CURRENT+PTE+MAP+CLOSE+NUL+REENTRY+DEBUG+CLOCK
HOOK=bytearray(bytes.fromhex('9c60fc b8d0000000 e800000000 5e 83c600 cd2071000100 0f93c0 0fb6c0 8944241c 619dc3'))
HOOK[16]=len(HOOK)-13
CALLBACK=bytearray(bytes.fromhex('9c60fc 5350 68 00000000 e8 00000000 83c40c 83f801 7503 619dc3 619dfc 31c0 31f6 cd20be000100 ebf8'))

def fixture(shims=SHIMS,hook=HOOK,callback=CALLBACK):
    blob=SERVICES+shims+hook
    start=192+len(blob)
    cb=bytearray(callback)
    struct.pack_into('<i',cb,11,112-(start+15))
    return raw_fixture(profile=p.RETIREMENT,service_bytes=blob+cb,extra_states=(start+6,))

class TestRetirementPack(unittest.TestCase):
    def test_profile(self):
        raw=fixture()
        parts=p.components(raw,p.RETIREMENT)
        self.assertEqual(p.audit_packed(p.pack(raw,p.RETIREMENT),parts,p.RETIREMENT),7)
    def test_shims_every_byte(self):
        for i in range(len(SHIMS)):
            bad=bytearray(SHIMS); bad[i]^=1
            with self.subTest(i=i),self.assertRaises(p.AuditError):
                p.pack(fixture(shims=bad),p.RETIREMENT)
    def test_callback_guard(self):
        for i in (1,4,15,18,22,24,26,35,37,38):
            if i>=len(CALLBACK): continue
            bad=bytearray(CALLBACK); bad[i]^=1
            with self.subTest(i=i),self.assertRaises(p.AuditError):
                p.pack(fixture(callback=bad),p.RETIREMENT)
        for i in (4,16,18,20):
            bad=bytearray(HOOK); bad[i]^=1
            with self.subTest(i=i),self.assertRaises(p.AuditError):
                p.pack(fixture(hook=bad),p.RETIREMENT)

if __name__=='__main__': unittest.main(verbosity=2)
