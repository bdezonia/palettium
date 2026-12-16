#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Independent encodings of native port shims, not an actual Watcom link."""
import struct
import unittest
from test_win31_observe_pack import raw_fixture
import pack_win31_observe as p

# Install, actual adjacent I/O callback and local enable. Encode the
# call to a third synthetic compiler target distinct from control/reply.
START=192
def shims(wide=False):
    pre=bytes.fromhex('9c60fc bae9000000 e800000000 5e')
    rest=bytes.fromhex('cd2096000100 b800000000 7210 bae9000000 cd2097000100 b801000000 8944241c 619dc3')
    addlen=6 if wide else 3
    delta=len(pre)+addlen+len(rest)-(len(pre)-1)
    add=b'\x81\xc6'+struct.pack('<i',delta) if wide else bytes((0x83,0xc6,delta))
    code=bytearray(pre+add+rest+bytes.fromhex('9c60fc 52515350 68'))
    state=START+len(code); code.extend(bytes(4))
    code.append(0xe8)
    call=START+len(code); code.extend(struct.pack('<i',40-call-4))
    code.extend(bytes.fromhex('81c414000000' if wide else '83c414'))
    code.extend(bytes.fromhex('8944241c 619dc3 9c60fc 8b5c2428 bae9000000 cd2098000100 619dc3'))
    return bytes(code),state,call

def raw(wide=False):
    code,state,_=shims(wide)
    return raw_fixture(profile=p.PORT,service_bytes=code,extra_states=(state,))

class TestPortPack(unittest.TestCase):
    def test_pack(self):
        for wide in (False,True):
            image=raw(wide)
            parts=p.components(image,p.PORT)
            packed=p.pack(image,p.PORT)
            self.assertEqual(p.audit_packed(packed,parts,p.PORT),7)
            self.assertEqual(p.audit_port_services(parts.payload[:parts.code_size])[0][0],START)
            with self.assertRaises(p.AuditError): p.pack(image)
    def test_corruption(self):
        code,state,call=shims()
        for off in range(len(code)):
            if state-START<=off<state-START+4 or call-START<=off<call-START+4:
                continue
            bad=bytearray(code); bad[off]^=1
            with self.subTest(off=off),self.assertRaises(p.AuditError):
                p.pack(raw_fixture(profile=p.PORT,service_bytes=bad,extra_states=(state,)),p.PORT)
        # The relocation, not merely instance bytes, must identify
        # the same private state and all three callbacks have distinct targets.
        with self.assertRaises(p.AuditError):
            p.pack(raw_fixture(profile=p.PORT,service_bytes=code),p.PORT)
        bad=bytearray(code); struct.pack_into('<i',bad,call-START,16-call-4)
        with self.assertRaises(p.AuditError):
            p.pack(raw_fixture(profile=p.PORT,service_bytes=bad,extra_states=(state,)),p.PORT)

if __name__=='__main__': unittest.main(verbosity=2)
