#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Watcom-shaped synthetic query with two C targets and three relocations."""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import pack_win31_marker as pack
from test_vxd_probe import query_fixture, marker_fixture, LE, DDB, FIX

# Offsets independently read from the GNU-assembled wrapper fixture.
CONTROL=16
STATES=(CONTROL+33,CONTROL+93)
CALLS=(CONTROL+39,CONTROL+98)
TARGETS=(0,8)


def linked_fixture():
    old=query_fixture()
    n=struct.unpack_from('<I',old,LE+0xc4)[0]
    # Synthetic C-call targets, NOT executable production VxD functions.
    code=bytearray(bytes.fromhex('b802000000c39090b801000000c39090')+
                   old[0x400:0x400+n])
    for pos,target in zip(CALLS,TARGETS):
        struct.pack_into('<i',code,pos,target-pos-4)
    for pos in STATES:
        struct.pack_into('<I',code,pos,56)
    old[0x400:0x400+len(code)]=code
    struct.pack_into('<I',old,LE+0xc4,len(code))
    struct.pack_into('<I',old,DDB+24,CONTROL)
    struct.pack_into('<3I',old,LE+0x110,0,14,21)
    struct.pack_into('<I',old,LE+0x70,0x135)
    old[FIX:FIX+21]=b''.join(
        struct.pack('<BBHBH',7,0,pos,2,56) for pos in STATES
    )+struct.pack('<BBHBH',7,0,24,1,CONTROL)
    return bytes(old),bytes(code)


class QueryPackTest(unittest.TestCase):
    def test_exact_code_and_loader_model(self):
        src,code=linked_fixture()
        result=pack.pack(src,query=True)
        packed=pack.audit_packed(result,query=True)
        self.assertEqual(result,pack.pack(src,query=True))
        dataoff=pack.u32(result,LE+0x80)
        ddb=pack.u32(result,LE+pack.u32(result,LE+0x5c)+5)
        self.assertEqual(dataoff,512)
        self.assertEqual(ddb,pack.align(len(code),4))
        expected=bytearray(code)
        for pos in STATES:struct.pack_into('<I',expected,pos,ddb+56)
        self.assertEqual(packed,expected)
        self.assertEqual(result[dataoff+ddb+56:dataoff+ddb+84],bytes(28))
        self.assertEqual(result[dataoff+ddb+12:dataoff+ddb+20],b'PALQ32  ')
        fixoff=LE+pack.u32(result,LE+0x6c)
        fixes=[struct.unpack_from('<BBHBH',result,fixoff+i*7) for i in range(3)]
        self.assertEqual(fixes,[(7,0,p,1,ddb+56) for p in STATES]+
                         [(7,0,ddb+24,1,CONTROL)])
        # Model the loader's ordinary absolute writes under distinct bases.
        for base in (0x1000,0x81000000):
            loaded=bytearray(result[dataoff:dataoff+ddb+84])
            for st,fl,pos,obj,target in fixes:
                self.assertEqual((st,fl,obj),(7,0,1))
                struct.pack_into('<I',loaded,pos,base+target)
            for pos in STATES:
                self.assertEqual(pack.u32(loaded,pos)-base,ddb+56)
            self.assertEqual(pack.u32(loaded,ddb+24)-base,CONTROL)
            for pos,target in zip(CALLS,TARGETS):
                disp=struct.unpack_from('<i',loaded,pos)[0]
                self.assertEqual(pos+4+disp,target)

    def test_input_fixup_rejection(self):
        src,_=linked_fixture()
        for pos in (FIX,FIX+2,FIX+4,FIX+5,FIX+7+2,FIX+14+5,
                    0x400+STATES[0],0x400+STATES[1],DDB+56,
                    0x400+CALLS[0]+3,LE+0x110+4):
            with self.subTest(pos=pos):
                bad=bytearray(src);bad[pos]^=1
                with self.assertRaises((pack.AuditError,struct.error)):
                    pack.pack(bad,query=True)
        with self.assertRaises(pack.AuditError):
            pack.pack(marker_fixture(),query=True)

    def test_output_fixup_rejection(self):
        result=pack.pack(linked_fixture()[0],query=True)
        h=lambda off:pack.u32(result,LE+off)
        base=h(0x80)
        ddb=pack.u32(result,LE+h(0x5c)+5)
        for pos in (LE+h(0x68)+4,LE+h(0x6c)+5,LE+h(0x6c)+7+5,
                    LE+h(0x6c)+14+5,base+STATES[0],base+STATES[1],
                    base+ddb+24,base+ddb+56,base+CONTROL):
            with self.subTest(pos=pos):
                bad=bytearray(result);bad[pos]^=1
                with self.assertRaises((pack.AuditError,struct.error)):
                    pack.audit_packed(bad,query=True)

    def test_build_wrapper(self):
        # The fake tools exercise the shell build only. The input is
        # a structural fixture, never a runnable driver.
        with tempfile.TemporaryDirectory() as td:
            root=Path(td)
            for name in ('tools/check_vxd_probe.py','tools/pack_win31_marker.py',
                         'windows/win31/vxd/build-queryprobe.sh',
                         'windows/win31/vxd/build-query32.sh'):
                dest=root/name
                dest.parent.mkdir(parents=True,exist_ok=True)
                shutil.copyfile(ROOT/name,dest)
            (root/'fixture.bin').write_bytes(linked_fixture()[0])
            bindir=root/'bin';bindir.mkdir()
            for name,body in (('wasm','exit 0'),('wcc386','exit 0'),
                              ('wlink','cp fixture.bin build/vxd/PALQUERY.386')):
                tool=bindir/name
                tool.write_text('#!/bin/sh\n'+body+'\n');tool.chmod(0o755)
            env=dict(os.environ,PATH=str(bindir)+':'+os.environ['PATH'])
            cmd=['sh','windows/win31/vxd/build-query32.sh']
            out=root/'build/vxd/PALQ32.386'
            run=lambda:subprocess.run(cmd,cwd=root,env=env,capture_output=True)
            r=run()
            self.assertEqual(r.returncode,0,r.stderr)
            self.assertEqual(out.read_bytes(),pack.pack(linked_fixture()[0],query=True))
            (bindir/'wlink').write_text('#!/bin/sh\nexit 1\n')
            self.assertNotEqual(run().returncode,0)
            self.assertFalse(out.exists())

    def test_cli_stale(self):
        with tempfile.TemporaryDirectory() as td:
            inp=Path(td)/'PALQUERY.386';out=Path(td)/'PALQ32.386'
            inp.write_bytes(linked_fixture()[0])
            cmd=[sys.executable,str(ROOT/'tools/pack_win31_marker.py'),
                 '--query',str(inp),str(out)]
            self.assertEqual(subprocess.run(cmd,capture_output=True).returncode,0)
            self.assertEqual(out.read_bytes(),pack.pack(inp.read_bytes(),query=True))
            inp.write_bytes(b'MZ')
            self.assertNotEqual(subprocess.run(cmd,capture_output=True).returncode,0)
            self.assertFalse(out.exists())

if __name__=='__main__':
    unittest.main(verbosity=2)
