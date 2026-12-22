#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Independent Win3.1 event ABI fixture and loader relocation checks."""
import struct
import unittest
from test_win31_observe_pack import raw_fixture, CONTROL
from test_vxd_probe import query_fixture, LE
import pack_win31_observe as p


def raw(refs=((22,35),(80,103),(141,174),(199,222)), corrupt=None):
    code=bytearray.fromhex(
        '9c60fc 8b5c2428 8b54242c b810000000 b90b000000 be00000000 cd2014000100 619dc3 '
        '9c60fc 5253 e800000000 83c408 619dc3 '
        '9c60fc 8b5c2428 cd2005000100 7218 8b54242c 8b442430 b91a040000 be00000000 '
        'cd2002001700 0f93c0 0fb6c0 8944241c 619dc3 '
        '9c60fc 0f93c0 0fb6c0 5052 e800000000 83c408 619dc3 '
        '9c60fc 8b5c2428 8b54242c 8b442430 be00000000 cd203d000100 8974241c 619dc3 '
        '9c60fc 8b742428 cd203e000100 619dc3 9c60fc 5352 e800000000 83c408 619dc3 '
        '9c60fc b816000000 be00000000 cd2041000100 0f93c0 0fb6c0 8944241c 619dc3 '
        '9c60fc 0fb6451d 5053 e800000000 83c408 619df9c3 9c58fac3 ff7424049dc3 '
        '8b442404 8b4004 c3 9c60fc cd2006000100 894c241c 619dc3 '
        '9c60fc cd2001000100 895c241c 619dc3 '
        '9c60fc 8b442428 c1e80c 8b4c242c 6a00 51 6a01 50 cd2061000100 83c410 8944241c 619dc3 '
        '9c60fc 8b442428 c1e80c 6a00 6a01 50 cd2063000100 83c40c 8944241c 619dc3 '
        '9c60fc 8b442428 c1e80c 6a00 6a01 50 cd2064000100 83c40c 8944241c 619dc3')
    for off,target in ((41,100),(115,120),(180,140),(232,156)):
        struct.pack_into('<i',code,off,target-(192+off+4))
    if corrupt is not None: code[corrupt]^=1
    end=CONTROL+struct.unpack_from('<I',query_fixture(),LE+0xc4)[0]
    return raw_fixture(profile=p.DISPLAY,service_bytes=code,
                       extra_states=(end+1,),wrapper_tail=bytes.fromhex('b800000000c3'),
                       code_refs=[(192+i,192+j) for i,j in refs])


class DisplayPack(unittest.TestCase):
    def test_display(self):
        image=raw()
        parts=p.components(image,p.DISPLAY)
        self.assertEqual(p.audit_packed(p.pack(image,p.DISPLAY),parts,p.DISPLAY),11)

    def test_bad_abi(self):
        for i in (0x1c,0x3c,0x41,0x4b,0x56,0x5b,0x6b,0x71,137,148,168,178,195,206,229,242,246,255,264,280,298,314,340,371):
            with self.subTest(i=i),self.assertRaises(p.AuditError):
                p.pack(raw(corrupt=i),p.DISPLAY)
        with self.assertRaises(p.AuditError):
            p.pack(raw(refs=((22,103),(80,35),(141,174),(199,222))),p.DISPLAY)


if __name__=='__main__': unittest.main()
