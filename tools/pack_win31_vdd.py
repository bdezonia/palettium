#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Audit/pack the explicitly selected system-only VDD lab, not a release VDD.

Accept the observed Watcom flat CODE / zero-file-pages BSS / _LDATA
layout with the original VDD DDB, audited lab ordinal 0Dh and its
matching map. No OEM binary or new code is an input to the packer.
"""
import argparse
from pathlib import Path
import re
import struct
from check_vxd_probe import AuditError, need
from pack_win31_marker import LE, PAGE, SECTOR, align, u16, u32, p32
from pack_win31_observe import header, records, take, emit, Parts, Profile

MAX_PAGES = 64
DEVICE = 0x000a
DESC = b'Palettium system-only VDD laboratory image'
PROFILE = Profile(b'PALVRAW ', b'VDD', DESC, 0, False)
MESSAGE = b'Palettium lab: VDD Check_Update_Soon is unsupported\0'
DDB_SIZE = 56
TABLE_SIZE = 14*4
DATA_SIZE = DDB_SIZE+TABLE_SIZE+len(MESSAGE)
SERVICES = tuple('PAL_VDD_'+s+'_SVC' for s in (
    'GET_VERSION','PIF_STATE','GET_GRAB_RTN','HIDE_CURSOR','SET_VM_TYPE',
    'GET_MOD_TIME','SET_HCUR_TRACK','MSG_CLEAR','MSG_FOREGROUND','MSG_BACKGROUND',
    'MSG_TEXT','MSG_CURSOR','QUERY_ACCESS','CHECK_UPDATE_SOON'))
BRIDGES = ('PAL_VDD_CONTROL','PAL_VDD_PAGE_FAULT','PAL_VDD_IO_TRAP','PAL_VDD_PM_API')
GRAB = 'PAL_VDD_LAB_GRAB_UNAVAILABLE'
GRAB_ADDRESS = '_pal_vdd_lab_grab_address'
DISPATCH = ('_pal_vdd_control_dispatch_native','_pal_vdd_page_resolve_native',
            '_pal_vdd_io_dispatch_native','_pal_vdd_pm_dispatch_native')


def parse_map(mapping, board, objects, trace=False, com2=False):
    """Map is independent corroboration for native symbol/section offsets."""
    need(board in ('vga','et4k'), 'unknown selected board')
    need('creating a Windows VxD dynamic link library' in mapping and
         re.search(r'Executable Image: .*[/\\]'+board+r'[/\\]PALVRAW\.386\s',
                   mapping), 'wrong raw map or board')
    segments = {}
    for name, cls, group, obj, offset, size in re.findall(
            r'^(_TEXT|_LTEXT|CONST2?|_DATA|_BSS|_LDATA)\s+(\w+)\s+(\w+)\s+'
            r'([0-9A-Fa-f]{4}):([0-9A-Fa-f]{8})\s+([0-9A-Fa-f]{8})\s*$',
            mapping, re.M):
        need(name not in segments,'duplicate mapped segment')
        segments[name] = (cls, group, int(obj,16),int(offset,16),int(size,16))
    need(set(segments)=={'_TEXT','_LTEXT','CONST','CONST2','_DATA','_BSS','_LDATA'},
         'unexpected segment inventory in MAP')
    code = segments['_TEXT'][4]
    thunk_start = align(code,4)
    need(code>0 and segments['_TEXT']==('CODE','AUTO',1,0,code) and
         segments['_LTEXT']==('CODE','AUTO',1,thunk_start,objects[0][0]-thunk_start)
         and objects[0][0]>thunk_start,'MAP/code extent mismatch')
    need(segments['_BSS']==('BSS','DGROUP',2,0,objects[1][0]) and
         segments['_LDATA']==('DATA','AUTO',3,0,objects[2][0]) and
         all(segments[n]==('DATA','DGROUP',2,0,0) for n in ('CONST','CONST2','_DATA')),
         'MAP/data extent mismatch')
    symbols={}
    for obj,offset,sym in re.findall(
            r'^([0-9A-Fa-f]{4}):([0-9A-Fa-f]{8})[+* ]\s*(\w+)\s*$',mapping,re.M):
        need(sym not in symbols, 'duplicate symbol in MAP: '+sym)
        symbols[sym]=(int(obj,16),int(offset,16))

    def offset(sym, obj, lo, hi):
        need(sym in symbols, 'missing MAP symbol '+sym)
        n,p=symbols[sym]
        need(n==obj and lo<=p<hi, 'MAP symbol outside expected extent: '+sym)
        return p

    need(offset('VDD_DDB',3,0,DATA_SIZE)==0 and
         offset('PAL_VDD_SERVICES',3,0,DATA_SIZE)==DDB_SIZE,
         'MAP DDB or service table mismatch')
    for sym in BRIDGES+SERVICES+(GRAB,GRAB_ADDRESS):
        offset(sym,1,thunk_start,objects[0][0])
    for sym in DISPATCH+('_pal_vdd_public_dispatch_native','_pal_vdd_platform_config',
                         'memcpy_','memset_','memmove_','memcmp_'):
        offset(sym,1,0,code)
    markers=('_pal_vdd_lab_mark','_pal_vdd_lab_control','_pal_vdd_lab_freeze','_pal_vdd_lab_layout','_pal_vdd_lab_exit')
    need(not com2 or trace, 'COM2 capture requires traced lab')
    serial_markers=('_pal_vdd_lab_event','_pal_vdd_lab_terminal','_pal_vdd_lab_first_loss')
    for sym in serial_markers:
        if com2: offset(sym,1,0,code)
        else: need(sym not in symbols, 'serial image requires --trace-com2')
    if trace:
        for sym in markers: offset(sym,1,0,code)
        offset('_pal_vdd_lab_update_stop',1,0,code)
    else:
        need(not any(sym in symbols for sym in markers), 'trace image requires --trace-isabugger')
    if '_pal_vdd_lab_update_stop' in symbols:
        offset('_pal_vdd_lab_update_stop',1,0,code)
    selected='_pal_vdd_system_board_'+board
    other='_pal_vdd_system_board_'+('vga' if board=='et4k' else 'et4k')
    offset(selected,1,0,code)
    need(other not in symbols,'unexpected second board binding')
    for sym in ('_pal_vdd_control_context','_pal_vdd_pm_context','_pal_vdd_public_context',
                '_pal_vdd_switch_context','_pal_vdd_io_context'):
        offset(sym,2,0,objects[1][0])
    need(len({symbols[sym] for sym in BRIDGES+SERVICES})==len(BRIDGES+SERVICES),
         'aliased callback/service symbols')
    return {sym:p for sym,(obj,p) in symbols.items() if obj==1}


def relative_target(code, pos):
    return pos+4+struct.unpack('<i',take(code,pos,4))[0]


def audit_bridges(code, symbols, bypos):
    """Check actual native bridge envelopes and call destinations.
    WASM spelling of two-register XOR/MOV can differ from GNU's."""
    starts=[symbols[s] for s in BRIDGES]
    bodies=(
        ('9c60fc8bc450e8','83c40485c0740783f8017406eb4d619df8c3619df9c3'),
        ('9c60fc5350e8','83c40883f8017533619dc3'),
        ('9c60fc8d44241c52515350e8','83c41083f8017518619dc3'),
        ('9c60fc5553e8','83c40883f8017503619dc3'),
    )
    # Native Watcom/WASM format observed with the real v0281 link.
    for i,(before,after) in enumerate(bodies):
        a=bytes.fromhex(before); z=bytes.fromhex(after)
        start=starts[i]; pos=start+len(a); end=pos+4+len(z)
        need(take(code,start,len(a))==a and take(code,pos+4,len(z))==z and
             relative_target(code,pos)==symbols[DISPATCH[i]],
             'native callback envelope/call mismatch: '+BRIDGES[i])
        need(not any(p<end and p+4>start for p in bypos),
             'unexpected relocation in callback bridge')
        if i<3:
            need(end==starts[i+1],'callback bridge gap')
    fatal=bytes.fromhex('619dfc33c033f6cd20be000100ebf8')
    need(take(code,end,len(fatal))==fatal and
         not any(p<end+len(fatal) and p+4>end for p in bypos),
         'wrong callback fatal branch')
    svc=[symbols[s] for s in SERVICES]
    common=svc[12]+9
    for i,start in enumerate(svc[:13]):
        raw=take(code,start,9)
        need(raw[:8]==bytes.fromhex('9c608bc4506a')+bytes((i,0xeb)) and
             start+9+int.from_bytes(raw[8:9],'little',signed=True)==common and
             not any(p<start+9 and p+4>start for p in bypos),
             'ring-0 thunk/ordinal mismatch')
    # Common bridge and lab-specific terminal fallback are in distinct
    # modules. Check exact cdecl call, never pretend the missing service works.
    tail=bytes.fromhex('83c40883f8017503619dc3')+fatal
    need(take(code,common,2)==b'\xfc\xe8' and
         relative_target(code,common+2)==symbols['_pal_vdd_public_dispatch_native'] and
         take(code,common+6,len(tail))==tail,
         'ring-0 dispatch/return/fatal mismatch')
    need(not any(p<common+6+len(tail) and p+4>common for p in bypos),
         'ring-0 call contains unexpected relocation')
    grab=symbols[GRAB]; getter=symbols[GRAB_ADDRESS]
    need(grab==common+6+len(tail) and getter==grab+1 and
         take(code,grab,2)==b'\xc3\xb8' and take(code,getter+5,1)==b'\xc3' and
         u32(code,getter+1)==grab and bypos.get(getter+1)==(0,getter+1,7,0,grab) and
         not any(p<getter+6 and p+4>grab and p!=getter+1 for p in bypos),
         'wrong resident lab grab callback or address relocation')
    lab=svc[-1]
    # v0313 checks the full-screen contract before the historical fatal
    # suffix. Verify both branches, ordinal, call target and frame restore.
    if take(code,lab,1)==b'\x9c':
        head=bytes.fromhex('9c60fc8bc4506a0de8')
        tail=bytes.fromhex('83c40883f8017503619dc3619d')
        pos=lab+len(head)
        end=pos+4+len(tail)
        need(take(code,lab,len(head))==head and
             relative_target(code,pos)==symbols['_pal_vdd_public_dispatch_native'] and
             take(code,pos+4,len(tail))==tail and
             not any(p<end and p+4>lab for p in bypos),
             'wrong full-screen update dispatch or frame restore')
        lab=end
    # v0283 adds a cdecl diagnostic call immediately following CLD;
    # v0282 raw artifacts remain packable without the optional trace.
    traced_stop='_pal_vdd_lab_update_stop' in symbols
    if traced_stop:
        need(take(code,lab,2)==b'\xfc\xe8' and
             relative_target(code,lab+2)==symbols['_pal_vdd_lab_update_stop'],
             'wrong lab ordinal diagnostic call')
        prefix=5
        stop=b'\xfc'+take(code,lab+6,15)
    else:
        prefix=0
        stop=take(code,lab,16)
    need(0<=len(code)-(lab+prefix+16)<=3 and
         code[lab+prefix+16:]==bytes(len(code)-(lab+prefix+16)) and stop[:4]==bytes.fromhex('fc33c0be') and
         stop[8:]==bytes.fromhex('cd20be000100ebf8') and
         bypos.get(lab+prefix+4)==(0,lab+prefix+4,7,2,DDB_SIZE+TABLE_SIZE) and
         not any(p<lab+prefix+16 and p+4>lab and p!=lab+prefix+4 for p in bypos),
         'not the explicit terminal lab ordinal 0Dh')


def components(image, mapping, board, trace=False, com2=False):
    h=header(image,max_pages=MAX_PAGES,device_id=DEVICE)
    need(h(0x44)==3 and h(0x84)==0 and h(0x94)==2 and h(0x2c)==DATA_SIZE,
         'not observed raw CODE/BSS/DATA VDD layout')
    objects=[struct.unpack_from('<6I',image,LE+h(0x40)+24*i) for i in range(3)]
    code,bss,data=objects
    cp=align(code[0],PAGE)//PAGE; bp=align(bss[0],PAGE)//PAGE
    need(code==(code[0],0x10000,0x2245,1,cp,0) and code[0]>0 and
         bss==(bss[0],0x10000+cp*PAGE,0x2043,cp+1,0,0) and bss[0]>0 and
         data==(DATA_SIZE,0x10000+(cp+bp)*PAGE,0x2243,cp+1,1,0) and
         cp+1==h(0x14) and cp+bp+1<=MAX_PAGES,
         'raw object flags, virtual bases or zero-page BSS extent mismatch')
    name=PROFILE.raw
    need(take(image,LE+h(0x58),h(0x5c)-h(0x58))==
         bytes([len(name)])+name+b'\0\0\0' and
         take(image,LE+h(0x5c),h(0x68)-h(0x5c))==struct.pack('<BBHBI',1,3,3,1,0)+b'\0',
         'raw resident name or sole DDB export mismatch')
    need(take(image,h(0x88),h(0x8c))==b'\x07VDD_DDB\x01\0\0',
         'unexpected raw nonresident export name')
    need(take(image,LE+h(0x70),h(0x80)-LE-h(0x70))==bytes(h(0x80)-LE-h(0x70)),
         'nonempty raw import data')
    # BSS has a virtual extent but no file pages. Keep virtual offsets,
    # not file offsets; materialize it as zeroes in the permanent object.
    bases=[obj[1]-code[1] for obj in objects]
    code_bytes=take(image,h(0x80),code[0])
    need(take(image,h(0x80)+code[0],cp*PAGE-code[0])==bytes(cp*PAGE-code[0]),
         'unexpected data in raw code padding')
    pieces=[bytearray(code_bytes),bytearray(bss[0]),
            bytearray(take(image,h(0x80)+cp*PAGE,DATA_SIZE))]
    syms=parse_map(mapping,board,objects,trace,com2)
    expect=struct.pack('<IHHBBH8s9I',0,0x030a,DEVICE,1,0,0,b'VDD     ',
                       0x28000000,syms[BRIDGES[0]],0,syms[BRIDGES[3]],0,0,0,56,14)
    expect+=struct.pack('<14I',*(syms[s] for s in SERVICES))+MESSAGE
    need(pieces[2]==expect,'raw DDB, service table or message disagrees with MAP')
    fix=records(image,h,objects)
    required={(2,24,7,0,syms[BRIDGES[0]]),(2,32,7,0,syms[BRIDGES[3]]),(2,48,7,2,56)}
    required.update((2,56+i*4,7,0,syms[s]) for i,s in enumerate(SERVICES))
    need({f for f in fix if f[0]==2}==required,'wrong DDB/service-table fixups')
    bypos={f[1]:f for f in fix if f[0]==0}
    audit_bridges(code_bytes,syms,bypos)
    outfix=[]
    for src,pos,kind,dest,target in fix:
        # Only observed internal absolute 32-bit source records. Ordinary
        # same-code relative calls have already been linked by Watcom.
        need(src in (0,2) and kind==7 and u32(pieces[src],pos)==target,
             'unsupported source kind or raw relocation operand')
        newtarget=bases[dest]+target
        p32(pieces[src],pos,newtarget)
        outfix.append((bases[src]+pos,newtarget))
    payload=b''.join(bytes(piece)+bytes(align(len(piece),PAGE)-len(piece))
                     if i<2 else bytes(piece) for i,piece in enumerate(pieces))
    return Parts(payload,bases[2],syms[BRIDGES[0]],sorted(outfix),len(code_bytes))


def audit_packed(image, parts):
    h=header(image,max_pages=MAX_PAGES,device_id=DEVICE)
    payload,off,control,fixes,_=parts
    n=align(len(payload),PAGE)//PAGE
    obj=struct.unpack_from('<6I',image,LE+h(0x40))
    need(h(0x44)==1 and h(0x14)==h(0x84)==n and h(0x94)==h(0x50)==0 and
         h(0x2c)==len(payload)-(n-1)*PAGE and h(0x78)==h(0x70)+1 and
         obj==(len(payload),0,0x2045,1,n,0),'wrong permanent VDD object')
    need(h(0x80)==align(LE+h(0x78)+1,SECTOR) and
         take(image,LE+h(0x70),h(0x80)-LE-h(0x70))==bytes(h(0x80)-LE-h(0x70)),
         'wrong packed import/padding')
    need(u16(image,4)*SECTOR-((SECTOR-u16(image,2))%SECTOR)==len(image),
         'wrong packed MZ extent')
    need(take(image,LE+h(0x58),h(0x5c)-h(0x58))==b'\x03VDD\0\0\0' and
         take(image,LE+h(0x5c),h(0x68)-h(0x5c))==
         struct.pack('<BBHBI',1,3,1,3,off)+b'\0\0','wrong packed VDD export')
    need(take(image,h(0x88),h(0x8c))==bytes([len(DESC)])+DESC+b'\0\0\0',
         'wrong packed description')
    actual=take(image,h(0x80),len(payload))
    need(actual==payload,'packed payload changed')
    parsed=records(image,h,[obj])
    need(parsed==[(0,p,7,0,t) for p,t in fixes],'packed fixups differ')
    need(all(u32(actual,p)==t for p,t in fixes),'packed fixup operand mismatch')
    need(u32(actual,off+24)==control and u32(actual,off+48)==off+56 and
         u32(actual,off+52)==14,'wrong packed DDB/service table')
    return len(parsed)


def pack(image, mapping, board, trace=False, com2=False):
    parts=components(image,mapping,board,trace,com2)
    packed=emit(image,parts,PROFILE,device_id=DEVICE)
    audit_packed(packed,parts)
    return packed,parts


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--board',choices=('et4k','vga'),required=True)
    parser.add_argument('--system-only-lab',action='store_true',required=True)
    parser.add_argument('--trace-isabugger',action='store_true',help='require traced lab symbols')
    parser.add_argument('--trace-com2',action='store_true',help='require host serial capture symbols')
    parser.add_argument('--raw',type=Path)
    parser.add_argument('--map',type=Path)
    parser.add_argument('--output',type=Path)
    args=parser.parse_args()
    folder=Path('build/vdd-raw')/args.board
    raw=args.raw or folder/'PALVRAW.386'
    mapping=args.map or folder/'PALVRAW.MAP'
    output=args.output or folder/('PALVDBG.386' if args.trace_isabugger else 'PALVLAB.386')
    if output.resolve() in (raw.resolve(),mapping.resolve()):
        parser.error('output must differ from raw inputs')
    try:
        output.unlink(missing_ok=True)
        packed,parts=pack(raw.read_bytes(),mapping.read_text(),args.board,args.trace_isabugger,args.trace_com2)
        output.parent.mkdir(parents=True,exist_ok=True)
        output.write_bytes(packed)
        count=audit_packed(output.read_bytes(),parts)
    except (OSError,UnicodeError,AuditError,struct.error) as exc:
        output.unlink(missing_ok=True)
        parser.exit(1,'VDD lab pack failed: %s; preserve raw/map for audit\n'%exc)
    print('PASS: VDD ID 000Ah, %d permanent pages, %d audited relocations (%d wide targets)'%
          (align(len(parts.payload),PAGE)//PAGE,count,sum(t>0xffff for _,t in parts.fixes)))
    print('Built %s (experimental system-only lab; not a supported VDD)'%output)


if __name__=='__main__':
    main()
