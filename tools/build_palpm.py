#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Build a standalone V86 and PM provider using the existing LE emitter."""
import struct
import subprocess
import tempfile
from pathlib import Path
from pack_win31_observe import (LE, PAGE, Profile, Parts, ddb, emit, header,
                                records, need, take)

ID=0x7e51
PROFILE=Profile(b'',b'PALPM',b'Palettium Win31 PM transfer lab',0,False)
OUT=Path('build/vxd/PALPM.386')


def build():
    OUT.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        obj=Path(tmp)/'pm.o'
        raw=Path(tmp)/'pm.bin'
        subprocess.run(['as','--32','-o',obj,'windows/win31/vxd/palpm.S'],check=True)
        need(b'R_386_' not in subprocess.check_output(['objdump','-r',obj]),'unexpected fixups')
        subprocess.run(['objcopy','-O','binary','-j','.text',obj,raw],check=True)
        code=raw.read_bytes()
    frame=Path('build/vxd/pmframe.bin').read_bytes()
    need(len(frame)==8889 and frame[1186:1204:2]==b'PALETTIUM','bad sample')
    need(len(code)<PAGE and code[16]==0xe9 and 21+struct.unpack_from("<i",code,17)[0]==1536 and code[32:35]==b'\x9c\x60\xfc'
         and code[1024:1027]==b'\x9c\x60\xfc' and code.endswith(b'\xc3'),'bad provider entries')
    table=bytearray(ddb(PROFILE.name,16,0x80000000))
    struct.pack_into('<H',table,6,ID)
    struct.pack_into('<II',table,28,1024,32)
    need(PAGE+len(table)==4152,'unexpected DDB layout')
    payload=code.ljust(PAGE,b'\0')+table+frame+bytes(15)
    need(len(payload)<=13312,'sample overlaps slot')
    payload=payload.ljust(13312+8976+4000,b'\0')
    fixes=[(PAGE+24,16),(PAGE+28,1024),(PAGE+32,32)]
    stub=bytearray(LE)
    stub[:2]=b'MZ'
    struct.pack_into('<11H',stub,2,0,0,0,4,0,0xffff,0,0xb8,0,0,0)
    struct.pack_into('<H',stub,24,0x40)
    struct.pack_into('<I',stub,60,LE)
    stub[64:69]=bytes.fromhex('b8 01 4c cd 21')
    image=emit(stub,Parts(payload,PAGE,16,fixes,len(code)),PROFILE,device_id=ID)
    h=header(image,device_id=ID)
    obj=struct.unpack_from('<6I',image,LE+h(0x40))
    need(obj==(len(payload),0,0x2045,1,7,0),'bad object')
    need(records(image,h,[obj])==[(0,p,7,0,t) for p,t in fixes],'bad PM relocations')
    need(take(image,h(0x80),len(payload))==payload,'changed resident data')
    need(take(image,LE+h(0x5c),11)==struct.pack('<BBHBI',1,3,1,3,PAGE)+bytes(2),'bad export')
    OUT.write_bytes(image)
    print('PASS: PALPM.386 lab ID 7E51, control/V86/PM relocations and separate DOS slot')


if __name__=='__main__':
    build()
