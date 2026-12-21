#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Structural fixtures for a selected system-only LE, not executable code."""
import struct
import sys
from pathlib import Path
import unittest

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import pack_win31_vdd as p

LE=0x80
PAGE=4096
TEXT=0x11c7b
THUNK=0x11c7c
PUB=0x11fc0
LAB=0x120c0
CODE_SIZE=0x120d0
BSS_SIZE=0x1dbc
DATA_SIZE=164
CP=19
BP=2
DDB=(CP+BP)*PAGE


def fixture(board='et4k',trace=False,fullscreen=False):
    guard=b''
    if fullscreen:
        guard=(bytes.fromhex('9c60fc8bc4506a0de8')+
               struct.pack('<i',0x150-(LAB+13))+
               bytes.fromhex('83c40883f8017503619dc3619d'))
    stop=LAB+len(guard)
    diagnostic=trace or fullscreen
    size=CODE_SIZE+len(guard)+(5 if diagnostic else 0)
    code=bytearray(size)
    # Four native callback envelopes and one common fatal continuation.
    # Calls go to synthetic C entry offsets, not executable functions.
    native=bytes.fromhex(
        '9c60fc8bc450 e800000000 83c40485c0740783f8017406eb4d619df8c3619df9c3'
        '9c60fc5350 e800000000 83c40883f8017533619dc3'
        '9c60fc8d44241c52515350 e800000000 83c41083f8017518619dc3'
        '9c60fc5553 e800000000 83c40883f8017503619dc3'
        '619dfc33c033f6cd20be000100ebf8')
    code[THUNK:THUNK+len(native)]=native
    syms={}; starts=(THUNK,THUNK+33,THUNK+54,THUNK+81)
    for i,(sym,tgt) in enumerate(zip(p.DISPATCH,(0x110,0x120,0x130,0x140))):
        pos=THUNK+(7,39,66,87)[i]
        assert code[pos-1]==0xe8
        struct.pack_into('<i',code,pos,tgt-pos-4)
        syms[sym]=(1,tgt)
        syms[p.BRIDGES[i]]=(1,starts[i])
    for i,sym in enumerate(p.SERVICES[:13]):
        syms[sym]=(1,PUB+9*i)
        code[PUB+9*i:PUB+9*(i+1)]=bytes.fromhex('9c608bc4506a')+bytes((i,0xeb,9*(12-i)))
    common=PUB+117
    tail=bytes.fromhex('fce80000000083c40883f8017503619dc3619dfc33c033f6cd20be000100ebf8')
    code[common:common+len(tail)]=tail
    syms['_pal_vdd_public_dispatch_native']=(1,0x150)
    struct.pack_into('<i',code,common+2,0x150-common-6)
    grab=common+len(tail)
    syms[p.GRAB]=(1,grab)
    syms[p.GRAB_ADDRESS]=(1,grab+1)
    code[grab:grab+7]=b'\xc3\xb8'+struct.pack('<I',grab)+b'\xc3'
    syms[p.SERVICES[-1]]=(1,LAB)
    code[LAB:]=guard+bytes.fromhex('fc33c0be70000000cd20be000100ebf8')
    if diagnostic:
        code[stop+1:stop+1]=b'\xe8'+struct.pack('<i',0x300-(stop+6))
        syms['_pal_vdd_lab_update_stop']=(1,0x300)
    if trace:
        syms.update(_pal_vdd_lab_mark=(1,0x310),
                    _pal_vdd_lab_control=(1,0x320),_pal_vdd_lab_freeze=(1,0x330),
                    _pal_vdd_lab_layout=(1,0x340),_pal_vdd_lab_exit=(1,0x350))
        assert len(code)==size
    for i,sym in enumerate(('_pal_vdd_platform_config','memcpy_','memset_','memmove_','memcmp_',
                            '_pal_vdd_system_board_'+board)):
        syms[sym]=(1,0x200+i*16)
    for i,sym in enumerate(('_pal_vdd_control_context','_pal_vdd_pm_context','_pal_vdd_public_context',
                            '_pal_vdd_switch_context','_pal_vdd_io_context')):
        syms[sym]=(2,0x100+i*16)
    syms.update(VDD_DDB=(3,0),PAL_VDD_SERVICES=(3,56))
    map_text='Executable Image: build/vdd-raw/'+board+'/PALVRAW.386\ncreating a Windows VxD dynamic link library\n'
    map_text+='\n'.join('%s %s %s %04x:%08x %08x'%row for row in (
        ('_TEXT','CODE','AUTO',1,0,TEXT),('_LTEXT','CODE','AUTO',1,THUNK,size-THUNK),
        ('CONST','DATA','DGROUP',2,0,0),('CONST2','DATA','DGROUP',2,0,0),
        ('_DATA','DATA','DGROUP',2,0,0),('_BSS','BSS','DGROUP',2,0,BSS_SIZE),
        ('_LDATA','DATA','AUTO',3,0,DATA_SIZE)))+'\n'
    map_text+='\n'.join('%04x:%08x  %s'%(o,v,s) for s,(o,v) in syms.items())+'\n'
    data=struct.pack('<IHHBBH8s9I',0,0x30a,10,1,0,0,b'VDD     ',0x28000000,
                     THUNK,0,starts[-1],0,0,0,56,14)
    data+=struct.pack('<14I',*(syms[s][1] for s in p.SERVICES))
    data+=b'Palettium lab: VDD Check_Update_Soon is unsupported\0'
    assert len(data)==DATA_SIZE
    # Independently encode the Watcom-style raw fixups. The first code
    # dword uses a 16-bit BSS target, but becomes >FFFFh when flattened.
    # A source list and straddling pair exercise the shared parser.
    for pos,target in ((12,0x120),(20,0x120),(PAGE-2,0x110),(40,0x11004)):
        struct.pack_into('<I',code,pos,target)
    groups=[bytearray() for _ in range(CP+1)]
    groups[0]+=struct.pack('<BBB BHhh',0x27,0,2,2,0x120,12,20)
    groups[0]+=struct.pack('<BBhBH',7,0,PAGE-2,1,0x110)
    groups[1]+=struct.pack('<BBhBH',7,0,-2,1,0x110)
    groups[0]+=struct.pack('<BBhBI',7,0x10,40,1,0x11004)
    groups[CP-1]+=struct.pack('<BBhBI',7,0x10,grab+2-(CP-1)*PAGE,1,grab)
    groups[CP-1]+=struct.pack('<BBhBH',7,0,stop+4+(5 if diagnostic else 0)-(CP-1)*PAGE,3,112)
    for pos,obj,dest in [(24,1,THUNK),(32,1,starts[-1]),(48,3,56)]+[
            (56+i*4,1,syms[s][1]) for i,s in enumerate(p.SERVICES)]:
        groups[CP]+=struct.pack('<BBhBI' if dest>65535 else '<BBhBH',
                              7,0x10 if dest>65535 else 0,pos,obj,dest)
    index=[0]
    for group in groups:index.append(index[-1]+len(group))
    hdr=bytearray(0xc4); hdr[:4]=b'LE\0\0'
    struct.pack_into('<HH',hdr,8,2,4)
    tables=bytearray()
    def add(field,value):
        struct.pack_into('<I',hdr,field,len(hdr)+len(tables))
        tables.extend(value)
    add(0x40,b''.join(struct.pack('<6I',*o) for o in (
        (size,0x10000,0x2245,1,CP,0),(BSS_SIZE,0x23000,0x2043,CP+1,0,0),
        (DATA_SIZE,0x25000,0x2243,CP+1,1,0))))
    add(0x48,b''.join((i+1).to_bytes(3,'big')+b'\0' for i in range(CP+1)))
    add(0x58,b'\x08PALVRAW \0\0\0')
    add(0x5c,struct.pack('<BBHBI',1,3,3,1,0)+b'\0')
    start=len(hdr)+len(tables)
    add(0x68,struct.pack('<%dI'%len(index),*index));add(0x6c,b''.join(groups))
    add(0x70,b'');add(0x78,b'\0')
    disk=LE+len(hdr)+len(tables)
    desc=b'\x07VDD_DDB\x01\0\0'
    for field,value in {0x10:0x8020,0x14:CP+1,0x28:PAGE,0x2c:DATA_SIZE,
                        0x30:len(hdr)+len(tables)-start,0x38:start-len(hdr),0x44:3,
                        0x80:disk,0x88:disk+CP*PAGE+DATA_SIZE,0x8c:len(desc),
                        0x94:2,0xc0:0x030a000a}.items(): struct.pack_into('<I',hdr,field,value)
    stub=bytearray(LE);stub[:2]=b'MZ';struct.pack_into('<I',stub,0x3c,LE)
    return bytes(stub+hdr+tables+code+bytes(CP*PAGE-len(code))+data+desc),map_text


class PackTest(unittest.TestCase):
    def test_native_shape(self):
        for board in ('et4k','vga'):
            raw,mapping=fixture(board)
            out,parts=p.pack(raw,mapping,board)
            self.assertEqual(out,p.pack(raw,mapping,board)[0])
            self.assertEqual(parts.ddb_off,DDB)
            self.assertEqual(len(parts.fixes),23)
            self.assertEqual(parts.payload[CP*PAGE:DDB],bytes(BP*PAGE))
            self.assertEqual(struct.unpack_from('<I',parts.payload,12)[0],CP*PAGE+0x120)
            self.assertEqual(struct.unpack_from('<I',parts.payload,20)[0],CP*PAGE+0x120)
            self.assertEqual(struct.unpack_from('<I',parts.payload,PAGE-2)[0],0x110)
            self.assertEqual(struct.unpack_from('<I',parts.payload,40)[0],0x11004)
            self.assertEqual(struct.unpack_from('<I',parts.payload,LAB+4)[0],DDB+112)
            self.assertEqual(struct.unpack_from('<I',parts.payload,DDB+48)[0],DDB+56)
            h=lambda field:struct.unpack_from('<I',out,LE+field)[0]
            self.assertEqual((h(0x14),h(0x84),h(0xc0)),(22,22,0x030a000a))
            self.assertEqual(h(0x80)%512,0)
            # Independently apply logical loader fixups at a nonzero base.
            base=0x00800000
            loaded=bytearray(parts.payload)
            for pos,target in parts.fixes:struct.pack_into('<I',loaded,pos,base+target)
            self.assertEqual(struct.unpack_from('<I',loaded,DDB+48)[0],base+DDB+56)
            self.assertEqual(struct.unpack_from('<I',loaded,12)[0],base+CP*PAGE+0x120)
            grab=p.parse_map(mapping,board,[(CODE_SIZE,), (BSS_SIZE,), (DATA_SIZE,)])[p.GRAB]
            self.assertEqual(loaded[grab],0xc3)
            self.assertEqual(struct.unpack_from('<I',loaded,grab+2)[0],base+grab)
            self.assertEqual(loaded[CP*PAGE:DDB],bytes(BP*PAGE))
            self.assertEqual(p.audit_packed(out,parts),23)
            mutated=bytearray(out);mutated[h(0x80)+CP*PAGE]=1
            with self.assertRaises(p.AuditError):p.audit_packed(mutated,parts)

    def test_fullscreen_service(self):
        for trace in (False,True):
            raw,mapping=fixture(trace=trace,fullscreen=True)
            packed,parts=p.pack(raw,mapping,'et4k',trace)
            self.assertEqual(p.audit_packed(packed,parts),23)
            disk=struct.unpack_from('<I',raw,LE+0x80)[0]
            for offset in (6,9,18,20,22,25):
                corrupt=bytearray(raw)
                corrupt[disk+LAB+offset]^=1
                with self.assertRaises(p.AuditError):
                    p.pack(corrupt,mapping,'et4k',trace)

    def test_serial_marker_contract(self):
        raw,mapping=fixture(trace=True)
        with self.assertRaises(p.AuditError):
            p.pack(raw,mapping,'et4k',True,True)
        row=next(x for x in mapping.splitlines() if '_pal_vdd_lab_layout' in x)
        for sym in ('event','terminal','first_loss'):
            mapping+='\n'+row.replace('lab_layout','lab_'+sym)
        p.pack(raw,mapping,'et4k',True,True)
        with self.assertRaises(p.AuditError):
            p.pack(raw,mapping,'et4k',True)

    def test_traced_native_shape(self):
        raw,mapping=fixture(trace=True)
        out,parts=p.pack(raw,mapping,'et4k',trace=True)
        self.assertEqual(struct.unpack_from('<I',parts.payload,LAB+9)[0],DDB+112)
        self.assertEqual(p.audit_packed(out,parts),23)
        with self.assertRaises(p.AuditError):p.pack(raw,mapping,'et4k')
        with self.assertRaises(p.AuditError):p.pack(raw,mapping.replace('_pal_vdd_lab_mark','_pal_vdd_lab_bad'),'et4k',trace=True)
        with self.assertRaises(p.AuditError):p.pack(raw,mapping.replace('_pal_vdd_lab_layout','_pal_vdd_missing_layout'),'et4k',trace=True)
        for offset in (LAB+1,LAB+2,LAB+7):
            bad=bytearray(raw);disk=struct.unpack_from('<I',bad,LE+0x80)[0];bad[disk+offset]^=1
            with self.assertRaises(p.AuditError):p.pack(bad,mapping,'et4k',trace=True)
        raw,mapping=fixture()
        with self.assertRaises(p.AuditError):p.pack(raw,mapping,'et4k',trace=True)

    def test_refuses_malformed_raw(self):
        raw,mapping=fixture()
        h=lambda field:struct.unpack_from('<I',raw,LE+field)[0]
        disk=h(0x80);fix=LE+h(0x6c)
        for pos in (LE+0xc0,LE+0xc4+24+8,LE+0xc4+24+16,
                    LE+h(0x5c)+2,fix, disk+12, disk+THUNK, disk+LAB,
                    disk+CP*PAGE+48,disk+CP*PAGE+56,disk+CODE_SIZE):
            corrupt=bytearray(raw);corrupt[pos]^=1
            with self.subTest(pos=hex(pos)),self.assertRaises(p.AuditError):
                p.pack(corrupt,mapping,'et4k')
        grab=p.parse_map(mapping,'et4k',[(CODE_SIZE,), (BSS_SIZE,), (DATA_SIZE,)])[p.GRAB]
        for pos in (grab,grab+1,grab+2,grab+6):
            corrupt=bytearray(raw); corrupt[disk+pos]^=1
            with self.assertRaises(p.AuditError):p.pack(corrupt,mapping,'et4k')
        for bad in (mapping.replace(p.GRAB,p.GRAB+'_BAD'),
                    mapping.replace(p.GRAB_ADDRESS,p.GRAB_ADDRESS+'_BAD'),
                    mapping.replace('memcpy_','_memcpy'),
                    mapping.replace('PAL_VDD_CONTROL','PAL_VDD_CONTROL_BAD'),
                    mapping.replace('00011c7c  PAL_VDD_CONTROL','00011c7d  PAL_VDD_CONTROL'),
                    mapping.replace('00001dbc','00001dbb'),
                    mapping.replace('et4k','vga')):
            with self.assertRaises(p.AuditError):p.pack(raw,bad,'et4k')
        with self.assertRaises(p.AuditError):p.pack(raw[:-1],mapping,'et4k')


if __name__=='__main__':
    unittest.main()
