#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Multi-page LE structural fixtures; not executable native drivers."""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import pack_win31_observe as p
from test_vxd_probe import query_fixture, LE, PAGE

# Independently assembled wrapper from the already proven query
# instruction sequence. Place it on second code page, with calls to
# two distinct synthetic C targets, not actual executable C functions.
CONTROL=PAGE+36
STATES=(CONTROL+33, CONTROL+93)
CALLS=(CONTROL+39, CONTROL+98)
SIZE=CONTROL+118
OFF=2*PAGE


def raw_fixture(extra=False,profile=p.OBSERVER,service_bytes=b'',extra_states=(),wrapper_tail=b'',code_refs=()):
    data_size=56+profile.state
    q=query_fixture()
    wrapper_size=struct.unpack_from('<I',q,LE+0xc4)[0]
    code=bytearray(bytes(SIZE))
    code[CONTROL:CONTROL+wrapper_size]=q[0x400:0x400+wrapper_size]
    code[CONTROL+wrapper_size:CONTROL+wrapper_size+len(wrapper_tail)]=wrapper_tail
    for pos,dest in zip(CALLS,(16,32)):
        struct.pack_into('<i',code,pos,dest-pos-4)
    code[192:192+len(service_bytes)]=service_bytes
    dpos=128 if extra else 0
    dobj=3 if extra else 2
    pages=4 if extra else 3
    for pos in STATES+tuple(extra_states):struct.pack_into('<I',code,pos,dpos+56)
    # Absolute list, plus a dword straddling the code page boundary;
    # and a self-relative call requiring conversion into a displacement.
    for pos,dest in ((48,16),(64,16),(PAGE-2,32)):
        struct.pack_into('<I',code,pos,dest)
    code[79]=0xe8
    rel=struct.pack('<BBhBH',8,0,80,1,32)
    grouped=[struct.pack('<BBB BHhh',0x27,0,2,1,16,48,64)+rel+
             struct.pack('<BBhBH',7,0,PAGE-2,1,32)+
             b''.join(struct.pack('<BBhBH',7,0,s,dobj,dpos+56) for s in extra_states if s<PAGE),
             struct.pack('<BBhBH',7,0,-2,1,32)+
             b''.join(struct.pack('<BBhBH',7,0,s-PAGE,dobj,dpos+56) for s in STATES+tuple(s for s in extra_states if s>=PAGE)),
             struct.pack('<BBhBH',7,0,dpos+24,1,CONTROL)]
    for pos,target in code_refs:
        struct.pack_into('<I',code,pos,target)
        grouped[pos//PAGE]+=struct.pack('<BBhBH',7,0,pos%PAGE,1,target)
    const=b''
    prefix=b''
    if extra:
        # C refers to a separate resident CONST object; that object
        # contains a relocated code pointer. DDB need not be DATA+0.
        struct.pack_into('<I',code,96,4)
        grouped[0]+=struct.pack('<BBhBH',7,0,96,2,4)
        grouped.insert(2,struct.pack('<BBhBH',7,0,0,1,32))
        const=struct.pack('<I',32)+b'constant data'
        prefix=struct.pack('<I',16)+bytes(dpos-4)
        grouped[-1]+=struct.pack('<BBhBH',7,0,0,1,16)
    index=[0]
    for g in grouped:index.append(index[-1]+len(g))
    hdr=bytearray(0xc4); hdr[:4]=b'LE\0\0'
    struct.pack_into('<HH',hdr,8,2,4)
    table=bytearray()
    def add(field,blob):
        struct.pack_into('<I',hdr,field,0xc4+len(table));table.extend(blob)
    objtab=struct.pack('<6I',len(code),0x10000,0x2245,1,2,0)
    if extra:
        objtab+=struct.pack('<6I',len(const),0x12000,0x2241,3,1,0)
    objtab+=struct.pack('<6I',data_size+dpos,0x10000+PAGE*(pages-1),
                        0x2243,pages,1,0)
    add(0x40,objtab)
    add(0x48,b''.join((i+1).to_bytes(3,'big')+b'\0' for i in range(pages)))
    add(0x58,bytes([len(profile.raw)])+profile.raw+b'\0\0\0')
    add(0x5c,struct.pack('<BBHBI',1,3,dobj,1,dpos)+b'\0')
    start=0xc4+len(table)
    add(0x68,struct.pack('<%dI'%len(index),*index))
    add(0x6c,b''.join(grouped))
    add(0x70,b'')
    add(0x78,b'\0')
    datastart=LE+0xc4+len(table)
    desc=bytes([len(profile.raw)])+profile.raw+b'\0\0\0'
    for k,v in {0x10:0x8020,0x14:pages,0x28:PAGE,0x2c:data_size+dpos,0x44:dobj,
                0x30:0xc4+len(table)-start,0x38:start-0xc4,
                0x80:datastart,0x88:datastart+PAGE*(pages-1)+data_size+dpos,0x8c:len(desc),
                0x94:2,0xc0:0x030a0000}.items():
        struct.pack_into('<I',hdr,k,v)
    stub=bytearray(LE);stub[:2]=b'MZ';struct.pack_into('<I',stub,0x3c,LE)
    ddb=struct.pack('<IHHBBH8s9I',0,0x030a,0,1,0,0,profile.raw,
                    0x7fffffff,CONTROL,0,0,0,0,0,0,0)
    if extra: const+=bytes(PAGE-len(const))
    return bytes(stub+hdr+table+code+bytes(OFF-len(code))+const+prefix+ddb+bytes(profile.state)+desc)


class TestPack(unittest.TestCase):
    def test_relocation_model(self):
        raw=raw_fixture()
        parts=p.components(raw)
        out=p.pack(raw)
        self.assertEqual(out,p.pack(raw))
        self.assertEqual(p.audit_packed(out,parts),6)
        h=lambda off:struct.unpack_from('<I',out,LE+off)[0]
        self.assertEqual(h(0x14),3)
        self.assertEqual(h(0x84),3)
        self.assertEqual(h(0x80)%512,0)
        self.assertEqual(h(0x2c),p.DATA)
        self.assertEqual(h(0x44),1)
        self.assertEqual(h(0xc0),0x030a0000)
        payload=out[h(0x80):h(0x88)]
        self.assertEqual(payload[OFF+12:OFF+20],b'PALOBS  ')
        self.assertEqual(payload[OFF+56:],bytes(p.STATE))
        self.assertEqual(struct.unpack_from('<i',payload,80)[0],32-84)
        index=struct.unpack_from('<4I',out,LE+h(0x68))
        self.assertEqual(index,(0,21,42,49))
        # Independent simulation of ordinary absolute loader writes at
        # two bases, including the cross-page source's negative replica.
        expected={48:16,64:16,PAGE-2:32,STATES[0]:OFF+56,
                  STATES[1]:OFF+56,OFF+24:CONTROL}
        for base in (0x10000,0x80200000):
            loaded=bytearray(payload); got={}
            for page in range(3):
                for pos in range(index[page],index[page+1],7):
                    src,flags,offset,obj,target=struct.unpack_from(
                        '<BBhBH',out,LE+h(0x6c)+pos)
                    self.assertEqual((src,flags,obj),(7,0,1))
                    source=page*PAGE+offset
                    self.assertEqual(expected[source],target)
                    got[source]=target
                    struct.pack_into('<I',loaded,source,base+target)
            self.assertEqual(got,expected)
            for source,target in expected.items():
                self.assertEqual(struct.unpack_from('<I',loaded,source)[0],base+target)
            for pos,target in zip(CALLS,(16,32)):
                self.assertEqual(pos+4+struct.unpack_from('<i',loaded,pos)[0],target)
    def test_const_and_nonzero_ddb(self):
        raw=raw_fixture(True)
        parts=p.components(raw);out=p.pack(raw)
        self.assertEqual(p.audit_packed(out,parts),9)
        h=lambda k:struct.unpack_from('<I',out,LE+k)[0]
        self.assertEqual(h(0x14),4)
        off=3*PAGE+128
        self.assertEqual(p.u32(out,LE+h(0x5c)+5),off)
        data=h(0x80)
        for src,dst in ((96,2*PAGE+4),(2*PAGE,32),
                        (3*PAGE,16),(STATES[0],off+56),(off+24,CONTROL)):
            self.assertEqual(p.u32(out,data+src),dst)
        self.assertEqual(out[data+2*PAGE+4:data+2*PAGE+17],b'constant data')
        self.assertEqual(out[data+off+56:data+off+p.DATA],bytes(p.STATE))
        # State target from compiler C (rather than audited wrapper) refused.
        rawbad=bytearray(raw)
        f=LE+p.u32(raw,LE+0x6c)
        idx=struct.unpack_from('<5I',raw,LE+p.u32(raw,LE+0x68))
        pos=f+idx[1]-7
        self.assertEqual(rawbad[pos+4],2)
        rawbad[pos+4]=3
        struct.pack_into('<H',rawbad,pos+5,128+56)
        with self.assertRaises(p.AuditError): p.pack(rawbad)
    def test_reject_input(self):
        raw=raw_fixture()
        h=lambda k:struct.unpack_from('<I',raw,LE+k)[0]
        f=LE+h(0x6c); d=h(0x80)
        # Source-list type, flags, count, target, relative
        # instruction, negative cross-page half, DDB, state, wrapper op.
        for pos in (f,f+1,f+2,f+3,f+4,
                    f+10+7+7+2,d+OFF+24,d+OFF+56,
                    d+CONTROL,LE+h(0x48)+3,LE+0x74,LE+0x44):
            with self.subTest(pos=pos):
                bad=bytearray(raw);bad[pos]^=1
                with self.assertRaises((p.AuditError,struct.error)):
                    p.pack(bad)
        bad=bytearray(raw); struct.pack_into('<h',bad,f+8,48)
        with self.assertRaises(p.AuditError): p.pack(bad)
        bad=bytearray(raw); bad[d+79]=0x90
        with self.assertRaises(p.AuditError): p.pack(bad)
    def test_reject_output(self):
        raw=raw_fixture(); parts=p.components(raw);out=p.pack(raw)
        h=lambda k:struct.unpack_from('<I',out,LE+k)[0]
        for pos in (LE+0x84,LE+0xc0,LE+h(0x6c)+2,LE+h(0x6c)+21+3,
                    h(0x80)+STATES[0],h(0x80)+OFF+24,
                    h(0x80)+OFF+56,h(0x80)+CONTROL,h(0x88)):
            with self.subTest(pos=pos):
                bad=bytearray(out);bad[pos]^=1
                with self.assertRaises((p.AuditError,struct.error)):
                    p.audit_packed(bad,parts)
    def test_fake_build(self):
        with tempfile.TemporaryDirectory() as td:
            root=Path(td)
            for file in ('tools/pack_win31_observe.py','tools/pack_win31_marker.py',
                         'tools/check_vxd_probe.py','windows/win31/vxd/build-observe.sh'):
                dest=root/file;dest.parent.mkdir(parents=True,exist_ok=True)
                shutil.copyfile(ROOT/file,dest)
            (root/'raw').write_bytes(raw_fixture())
            bindir=root/'bin';bindir.mkdir()
            for name,body in (('wasm','exit 0'),('wcc386','exit 0'),
                              ('wlink','cp raw build/vxd/PALOBRAW.386')):
                tool=bindir/name;tool.write_text('#!/bin/sh\n'+body+'\n');tool.chmod(0o755)
            env=dict(os.environ,PATH=str(bindir)+':'+os.environ['PATH'])
            cmd=['sh','windows/win31/vxd/build-observe.sh']
            out=root/'build/vxd/PALOBS.386'
            run=lambda:subprocess.run(cmd,cwd=root,env=env,capture_output=True)
            r=run()
            self.assertEqual(r.returncode,0,r.stderr)
            self.assertEqual(out.read_bytes(),p.pack(raw_fixture()))
            (root/'raw').write_bytes(b'bad')
            self.assertNotEqual(run().returncode,0)
            self.assertFalse(out.exists())
            self.assertEqual((root/'build/vxd/PALOBRAW.386').read_bytes(),b'bad')
if __name__=='__main__':
    unittest.main(verbosity=2)
