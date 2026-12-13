#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Narrow, original Win3.1 LE packaging experiment for our PALMARK only.

Input must pass the existing marker audit and have exactly the observed
two-object Watcom layout. Output contains the identical marker code,
a newly generated DDB, one ordinary relocation and original metadata.
No reference/OEM driver is an input. Not a general VxD linker.
"""
import argparse
from pathlib import Path
import struct

from check_vxd_probe import audit, audit_marker_control, need, AuditError

NAME = b'PALCOMP'
PAGE = 4096
SECTOR = 512
HEADER = 0xc4
LE = 0x80
DESC = b'Palettium v0231 compatibility marker'


def u16(b, p):
    return struct.unpack_from('<H', b, p)[0]


def u32(b, p):
    return struct.unpack_from('<I', b, p)[0]


def p32(b, p, v):
    struct.pack_into('<I', b, p, v)


def align(v, n):
    return (v+n-1)//n*n


def marker_code(image):
    audit(image, marker=True)
    le = u32(image, 0x3c)
    h = lambda off: u32(image, le+off)
    need(le == LE and h(0x18) == 0 and h(0x14) == h(0x44) == 2,
         'expected two-object direct Watcom marker')
    table = le+h(0x40)
    a = struct.unpack_from('<6I', image, table)
    b = struct.unpack_from('<6I', image, table+24)
    need(a[3:5] == (1,1) and b[0] == 56 and b[3:5] == (2,1),
         'unexpected Watcom marker object layout')
    ent = le+h(0x5c)
    need(u16(image,ent+2)==2 and u32(image,ent+5)==0,
         'unexpected DDB position')
    pm = le+h(0x48)
    need(image[pm:pm+8] == bytes.fromhex('0000010000000200'),
         'unexpected marker page map')
    fix = le+h(0x6c)
    end = le+h(0x70)
    need(image[fix:end] == struct.pack('<BBHBH',7,0,24,1,0),
         'unexpected marker control fixup')
    code = image[h(0x80):h(0x80)+a[0]]
    used = audit_marker_control(lambda off,n: code[off:off+n])
    need(used == len(code), 'unexpected extra marker code bytes')
    return code


def make_ddb():
    # Undefined ID, late initialization; no APIs or service table.
    return struct.pack('<IHHBBH8s9I',0,0x030a,0,1,0,0,
                       NAME.ljust(8),0x80000000,0,0,0,0,0,0,0,0)


def pack(image):
    code = marker_code(image)
    off = align(len(code), 4)
    payload = code + bytes(off-len(code)) + make_ddb()
    need(len(payload) < PAGE, 'marker does not fit a page')
    hdr = bytearray(HEADER)
    hdr[:4] = b'LE\0\0'
    struct.pack_into('<HH',hdr,8,2,4)
    tables = bytearray()

    def append(field, data):
        p32(hdr,field,HEADER+len(tables))
        tables.extend(data)

    append(0x40,struct.pack('<6I',len(payload),0,0x2045,1,1,0))
    append(0x48,b'\0\0\1\0')
    append(0x58,bytes([len(NAME)])+NAME+b'\0\0\0')
    append(0x5c,struct.pack('<BBHBI',1,3,1,3,off)+b'\0\0')
    fix_start = HEADER+len(tables)
    append(0x68,struct.pack('<II',0,7))
    append(0x6c,struct.pack('<BBHBH',7,0,off+24,1,0))
    append(0x70,b'\0')   # zero imported modules
    append(0x78,b'\0')   # empty import procedure name table
    data_start = align(LE+HEADER+len(tables),SECTOR)
    desc = bytes([len(DESC)])+DESC+b'\0\0\0'
    for field,value in {
        0x10:0x8020,0x14:1,0x28:PAGE,0x2c:len(payload),
        0x30:HEADER+len(tables)-fix_start,0x38:fix_start-HEADER,
        0x44:1,0x80:data_start,0x84:1,
        0x88:data_start+len(payload),0x8c:len(desc),
        0xc0:0x030a0000,
    }.items():
        p32(hdr,field,value)
    # Preserve the Watcom DOS stub, adjust its declared file length.
    stub = bytearray(image[:LE])
    length = data_start+len(payload)+len(desc)
    struct.pack_into('<HH',stub,2,length%SECTOR,align(length,SECTOR)//SECTOR)
    prefix = stub+hdr+tables
    out = bytes(prefix+bytes(data_start-len(prefix))+payload+desc)
    audit_packed(out,code)
    return out


def audit_packed(b, expected_code=None):
    need(b[:2]==b'MZ' and u32(b,0x3c)==LE and b[LE:LE+4]==b'LE\0\0',
         'wrong canonical signature')
    need(u16(b,4)*SECTOR-((SECTOR-u16(b,2))%SECTOR)==len(b),
         'wrong DOS file length')
    h=lambda x:u32(b,LE+x)
    for k,v in {8:0x40002,0x10:0x8020,0x14:1,0x18:0,0x28:PAGE,
                0x40:HEADER,0x44:1,0x74:0,0x84:1,0xc0:0x030a0000}.items():
        need(h(k)==v,'wrong canonical header field %02x'%k)
    # Strict shape: all tables contiguous, no hidden alternate entry or
    # loader directives, and exact zero sector padding.
    offsets = {0x40:HEADER, 0x48:HEADER+24, 0x58:HEADER+28}
    offsets[0x5c]=offsets[0x58]+len(NAME)+4
    offsets[0x68]=offsets[0x5c]+11
    offsets[0x6c]=offsets[0x68]+8
    offsets[0x70]=offsets[0x6c]+7
    offsets[0x78]=offsets[0x70]+1
    for k,v in offsets.items():
        need(h(k)==v,'wrong canonical table offset %02x'%k)
    table_end=LE+offsets[0x78]+1
    need(h(0x80)==align(table_end,SECTOR) and h(0x80)<=len(b),
         'unaligned canonical file pages')
    need(b[table_end-2:table_end]==b'\0\0' and
         b[table_end:h(0x80)]==bytes(h(0x80)-table_end),
         'unexpected imports or sector padding')
    # These optional structures are absent in this deliberately tiny file.
    for k in (4,0x0c,0x1c,0x20,0x24,0x34,0x3c,0x4c,0x50,0x54,
              0x60,0x64,0x7c,0x90,0x94,0x98,0x9c,0xa0,0xa4,0xa8,
              0xac,0xb0,0xb4,0xb8,0xbc):
        need(h(k)==0,'unexpected canonical header field %02x'%k)
    size,base,flags,first,count,res=struct.unpack_from('<6I',b,LE+h(0x40))
    need((base,flags,first,count,res)==(0,0x2045,1,1,0) and
         56<size<PAGE and h(0x2c)==size,'wrong permanent object')
    need(b[LE+h(0x48):LE+h(0x48)+4]==b'\0\0\1\0','wrong page map')
    names=bytes([len(NAME)])+NAME+b'\0\0\0'
    need(b[LE+h(0x58):LE+h(0x5c)]==names,'wrong resident name')
    e=LE+h(0x5c)
    need(b[e:e+5]==b'\x01\x03\x01\x00\x03' and b[e+9:e+11]==b'\0\0',
         'wrong sole DDB export')
    off=u32(b,e+5)
    need(off+56==size and off%4==0,'wrong DDB offset')
    payload=b[h(0x80):h(0x80)+size]
    need(payload[off:]==make_ddb(),'wrong DDB contents')
    code=payload[:off]
    used=audit_marker_control(lambda pos,n:code[pos:pos+n])
    need(align(used,4)==off and code[used:]==bytes(off-used),'wrong code extent')
    if expected_code is not None:
        need(code[:used]==expected_code,'marker code changed')
    need(b[LE+h(0x68):LE+h(0x6c)]==struct.pack('<II',0,7),'wrong fixup index')
    need(b[LE+h(0x6c):LE+h(0x70)]==struct.pack('<BBHBH',7,0,off+24,1,0),
         'wrong sole relocation')
    need(h(0x38)==h(0x68)-HEADER and h(0x30)==h(0x78)+1-h(0x68),
         'wrong header table extents')
    need(h(0x88)==h(0x80)+size and h(0x88)+h(0x8c)==len(b)
         and b[h(0x88):]==bytes([len(DESC)])+DESC+b'\0\0\0',
         'wrong nonresident description')
    return code[:used]


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('input',type=Path)
    ap.add_argument('output',type=Path)
    args=ap.parse_args()
    if args.input.resolve()==args.output.resolve():
        ap.error('input and output must differ')
    try:
        args.output.unlink(missing_ok=True)
        result=pack(args.input.read_bytes())
        args.output.parent.mkdir(parents=True,exist_ok=True)
        args.output.write_bytes(result)
        audit_packed(args.output.read_bytes())
    except (AuditError,OSError,struct.error) as exc:
        args.output.unlink(missing_ok=True)
        ap.exit(1,'Compatibility pack failed: %s\n'%exc)
    print('PASS: PALCOMP Win3.1 compatibility LE, identical original marker code')
    print('Built %s (intentional startup-stop diagnostic)'%args.output)


if __name__=='__main__':
    main()
