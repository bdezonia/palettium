#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Fail-closed Win3.1 LE compatibility packer for PALOBS, PALMEM, PALBACK, PALPORT, PALMAP and PALRET.

Accept only ordinary resident Watcom CODE and CONST/DATA (DDB/zero state), internal
32-bit offset (and near-relative) fixups, bounded pages. Flatten at page
boundaries, keeping existing C relative code and the native-proven LE
metadata. Unknown object layouts, imports and fixup types are errors.
The verified v0231/v0232 packer is deliberately left untouched.
"""
import argparse
import re
from pathlib import Path
import struct
from collections import namedtuple
from check_vxd_probe import AuditError, need, audit_life_control
from pack_win31_marker import LE, HEADER, PAGE, SECTOR, align, u16, u32, p32

RAW_NAME=b'PALOBRAW'
NAME=b'PALOBS'
DESC=b'Palettium v0235 VM registry observer'
STATE=484
DATA=56+STATE
Profile=namedtuple("Profile","raw name desc state memory")
OBSERVER=Profile(RAW_NAME,NAME,DESC,STATE,False)
MEMORY=Profile(b'PALMERAW',b'PALMEM',b'Palettium v0237 private page probe',164,True)
BACKING=Profile(b'PALBKRAW',b'PALBACK',b'Palettium v0238 VM backing probe',3544,True)
PORT=Profile(b'PALPORAW',b'PALPORT',b'Palettium v0245 isolated port probe',60,False)
MAPPING=Profile(b'PALMPRAW',b'PALMAP',b'Palettium v0246 isolated page map probe',92,True)
RETIREMENT=Profile(b'PALRTRAW',b'PALRET',b'Palettium v0347 isolated V86 retirement probe',252,True)
DISPLAY=Profile(b'PALDSRAW',b'PALDISP',b'Palettium v0337 VM lifetime observation',544,False)
MAX_PAGES=16
Parts=namedtuple("Parts","payload ddb_off control fixes code_size")


def take(b,p,n):
    need(0<=p<=len(b) and 0<=n<=len(b)-p,'truncated LE extent')
    return b[p:p+n]


def ddb(name,control,order):
    return struct.pack('<IHHBBH8s9I',0,0x030a,0,1,0,0,
                       name.ljust(8),order,control,0,0,0,0,0,0,0)


def header(image, *, max_pages=MAX_PAGES, device_id=0):
    need(take(image,0,2)==b'MZ' and u32(image,0x3c)==LE and
         take(image,LE,4)==b'LE\0\0','not a direct little-endian Watcom LE')
    take(image,LE,HEADER)
    h=lambda off:u32(image,LE+off)
    need(h(8)==0x40002 and h(0x10)==0x8020 and h(0x28)==PAGE and
         2<=h(0x14)<=max_pages,'not a bounded static Win3.1 LE')
    for k in (4,0xc,0x18,0x1c,0x20,0x24,0x34,0x3c,0x4c,0x54,
              0x60,0x64,0x74,0x7c,0x90,0x98,0x9c,0xa0,0xa4,
              0xa8,0xac,0xb0,0xb4,0xb8,0xbc):
        need(h(k)==0,'unsupported optional LE header field %02x'%k)
    need(h(0xc0) in ((0,0x030a0000) if device_id==0 else (0x030a0000|device_id,)),'wrong SDK or assigned device ID')
    need(h(0x40)==HEADER and 1<=h(0x44)<=4,'unexpected object table')
    need(h(0x48)==HEADER+24*h(0x44),'unexpected page map offset')
    endmap=h(0x48)+4*h(0x14)
    need(h(0x50) in (0,endmap) and h(0x58)==endmap,
         'unexpected resource/name table')
    need(h(0x58)<h(0x5c)<h(0x68)<h(0x6c)<=h(0x70)<=h(0x78),
         'invalid LE table order')
    need(h(0x6c)==h(0x68)+4*(h(0x14)+1),'wrong fixup page index extent')
    need(h(0x38)==h(0x68)-HEADER and h(0x30)==h(0x78)+1-h(0x68),
         'wrong loader/fixup extents')
    need(h(0x78)==h(0x70) or h(0x78)==h(0x70)+1,'unexpected import table')
    need(LE+h(0x78)+1<=h(0x80) and 0<=h(0x2c)<=PAGE,
         'bad file page extent')
    need(h(0x88)==h(0x80)+PAGE*(h(0x14)-1)+(h(0x2c) or PAGE) and
         h(0x88)+h(0x8c)==len(image),'unexpected trailing content')
    for i in range(h(0x14)):
        need(take(image,LE+h(0x48)+4*i,4)==(i+1).to_bytes(3,'big')+b'\0',
             'nonsequential or non-file-backed page')
    return h


def records(image,h,objects):
    """Parse exact logical page relocations. Coalesce paired cross-page
    records only when both halves refer to exactly the same target."""
    pcount=h(0x14)
    index=struct.unpack_from('<%dI'%(pcount+1),image,LE+h(0x68))
    need(index[0]==0 and index[-1]==h(0x70)-h(0x6c) and
         all(a<=b for a,b in zip(index,index[1:])), 'bad fixup page index')
    table=LE+h(0x6c)
    seen={}
    for page in range(pcount):
        obj=next((i for i,o in enumerate(objects)
                  if o[3]-1<=page<o[3]-1+o[4]),None)
        need(obj is not None,'page without object')
        local=page-(objects[obj][3]-1)
        data=take(image,table+index[page],index[page+1]-index[page])
        p=0
        while p<len(data):
            src,flags=take(data,p,2); p+=2
            need(src in (7,8,0x27,0x28) and flags in (0,0x10,0x40,0x50),
                 'unsupported fixup encoding src=%02x target=%02x'%(src,flags))
            listed=bool(src&0x20); kind=src&15
            if listed:
                count=take(data,p,1)[0]; p+=1
                need(count>0,'empty source list')
            else:
                offsets=[struct.unpack('<h',take(data,p,2))[0]]; p+=2
            width=2 if flags&0x40 else 1
            dest=int.from_bytes(take(data,p,width),'little')-1; p+=width
            width=4 if flags&0x10 else 2
            target=int.from_bytes(take(data,p,width),'little'); p+=width
            need(0<=dest<len(objects) and target<objects[dest][0],
                 'fixup target outside initialized object')
            if listed:
                offsets=struct.unpack('<%dh'%count,take(data,p,2*count)); p+=2*count
            for offset in offsets:
                pos=local*PAGE+offset
                need(-3<=offset<PAGE and 0<=pos<=objects[obj][0]-4,
                     'fixup source outside initialized object')
                key=(obj,pos,kind,dest,target)
                pages=seen.setdefault(key,set())
                need(page not in pages,'duplicate fixup in logical page')
                pages.add(page)
        need(p==len(data),'truncated fixup record')
    # Reject overlapping fixup sources, ambiguous targets and partial
    # straddling records. A 4-byte source touching two pages needs both.
    occupied=set()
    for (obj,pos,kind,dest,target),pages in seen.items():
        first=objects[obj][3]-1
        need(pages=={first+pos//PAGE,first+(pos+3)//PAGE},
             'missing or extraneous cross-page fixup half')
        bytekeys={(obj,pos+i) for i in range(4)}
        need(not occupied&bytekeys,'overlapping relocations')
        occupied.update(bytekeys)
    return sorted(seen)


def wrapper(code,control):
    need(0<=control<len(code),'control outside code')
    used, states, calls=audit_life_control(
        lambda off,n:take(code,control+off,n),query=True)
    return (control,control+used),tuple(control+s for s in states),tuple(control+c for c in calls)


def audit_memory_services(code):
    """Match the three exact native shims, including argument order,
    all-register preservation, cdecl cleanup, and EAX/EDX extraction.
    Allow either legal immediate size for push/add chosen by WASM."""
    def push(value):
        return b'(?:'+re.escape(bytes((0x6a,value)))+b'|'+re.escape(
            b'\x68'+struct.pack('<I',value))+b')'
    def add(value):
        return b'(?:'+re.escape(bytes((0x83,0xc4,value)))+b'|'+re.escape(
            b'\x81\xc4'+struct.pack('<I',value))+b')'
    start=re.escape(b'\x9c\x60\xfc\x8b\x44\x24\x2c')
    out=re.escape(b'\x8b\x4c\x24\x30\x89\x11')
    end=re.escape(b'\x89\x44\x24\x1c\x61\x9d\xc3')
    spans=[]
    for ordinal,args,cleanup,result in (
        (0x53,push(9)+push(0)*5+push(1),32,out),
        (0x58,push(0),8,out),(0x55,push(0),8,b'')):
        service=re.escape(b'\xcd\x20'+struct.pack('<I',0x10000|ordinal))
        pattern=start+args+re.escape(b'\x50')+service+add(cleanup)+result+end
        matches=list(re.finditer(pattern,code))
        need(len(matches)==1,'missing or ambiguous native page service %02x'%ordinal)
        spans.append(matches[0].span())
    need(len(set(spans))==3,'overlapping native services')
    return tuple(spans)


def audit_port_services(code):
    """Check the exact isolated install/global-enable, callback and
    local-enable shims. No direct port instruction or disable path.
    The install target must be the immediately following audited
    callback; allow alternate legal immediate sizes for WASM."""
    start=bytes.fromhex('9c60fc bae9000000 e800000000 5e')
    starts=[m.start() for m in re.finditer(re.escape(start),code)]
    need(len(starts)==1,'missing/ambiguous diagnostic install entry')
    begin=starts[0]
    cursor=begin+len(start)
    ip=cursor-1 # return IP of the call immediately preceding POP ESI

    def exact(blob):
        nonlocal cursor
        need(take(code,cursor,len(blob))==blob,'wrong diagnostic port shim')
        cursor+=len(blob)

    def read(n):
        nonlocal cursor
        value=take(code,cursor,n); cursor+=n
        return value

    opcode=read(2)
    need(opcode in (b'\x83\xc6',b'\x81\xc6'),'wrong I/O callback displacement')
    delta=int.from_bytes(read(1 if opcode[0]==0x83 else 4),'little',signed=True)
    exact(bytes.fromhex('cd2096000100 b800000000'))
    cond=read(2)
    need(cond[0]==0x72 and cond[1]<128,'install must check carry')
    failed=cursor+cond[1]
    exact(bytes.fromhex('bae9000000 cd2097000100 b801000000'))
    need(cursor==failed,'install failure must skip global enable')
    exact(bytes.fromhex('8944241c 619dc3'))
    need(cursor==ip+delta,'install points outside audited callback')
    exact(bytes.fromhex('9c60fc 52515350 68'))
    state=cursor; read(4)
    exact(b'\xe8')
    call=cursor; read(4)
    op=read(2)
    if op==b'\x83\xc4': exact(b'\x14')
    else:
        need(op==b'\x81\xc4','wrong callback stack cleanup')
        exact(b'\x14\0\0\0')
    exact(bytes.fromhex('8944241c 619dc3'))
    exact(bytes.fromhex('9c60fc 8b5c2428 bae9000000 cd2098000100 619dc3'))
    # Exact native instructions above; only state and relative call
    # operands are relocatable within this span.
    return (begin,cursor),state,call

def audit_mapping_services(code):
    """One init-only reclaimed V86 page, NUL handle, scalar page map
    and read-only PTE copy from a trusted VM's high linear alias.
    No physical mapping or direct page-table modification."""
    def push(value):
        wide=re.escape(b'\x68'+struct.pack('<I',value))
        return (b'(?:'+re.escape(bytes((0x6a,value)))+b'|'+wide+b')'
                if value<128 else wide)
    def add(value):
        return b'(?:'+re.escape(bytes((0x83,0xc4,value)))+b'|'+re.escape(
            b'\x81\xc4'+struct.pack('<I',value))+b')'
    def service(ordinal):
        return re.escape(b'\xcd\x20'+struct.pack('<I',0x10000|ordinal))
    start=re.escape(bytes.fromhex('9c60fc'))
    tail=re.escape(bytes.fromhex('8944241c 619dc3'))
    pte=(re.escape(bytes.fromhex('8b5c2428 8b44242c 85db 7405 034304 72'))+
         b'(?P<skip>.)'+re.escape(bytes.fromhex('c1e80c 8b4c2430'))+
         push(0)+re.escape(b'\x51')+push(1)+re.escape(b'\x50')+
         service(0x61)+add(16)+re.escape(bytes.fromhex('eb02'))+
         b'(?:\x31\xc0|\x33\xc0)')
    patterns=(
        push(0x408)+push(0x1000)+service(0xa8)+add(8),
        service(0x6a),
        re.escape(bytes.fromhex('8b442428 8b4c242c 8b542430'))+
        push(0)+push(0)+push(1)+re.escape(bytes.fromhex('525150'))+
        service(0x5d)+add(24),
        pte,
    )
    spans=[]
    for index,body in enumerate(patterns):
        matches=list(re.finditer(start+body+tail,code,re.DOTALL))
        need(len(matches)==1,'missing/ambiguous native mapping shim %d'%index)
        m=matches[0]
        if index==3:
            # Carry branch must land exactly on XOR EAX,EAX.
            need(m.end('skip')+m.group('skip')[0]==m.end()-len(bytes.fromhex('8944241c 619dc3'))-2,
                 'PTE address overflow must skip service')
        spans.append(m.span())
    need(all(b<=c or d<=a for i,(a,b) in enumerate(spans)
             for c,d in spans[i+1:]),'overlapping mapping services')
    return tuple(spans)


def audit_retirement_services(code):
    """Fixed D0h reservation, mapping, PTE and closure shims.
    Validate the page-only callback, its exact state/call operands,
    retry gate and terminal refusal. No EBP-based frame access."""
    def push(value):
        wide=re.escape(b'\x68'+struct.pack('<i',value))
        return (b'(?:'+re.escape(bytes((0x6a,value&255)))+b'|'+wide+b')'
                if -128<=value<128 else wide)
    def add(value):
        return b'(?:'+re.escape(bytes((0x83,0xc4,value)))+b'|'+re.escape(
            b'\x81\xc4'+struct.pack('<I',value))+b')'
    def service(ordinal):
        return re.escape(b'\xcd\x20'+struct.pack('<I',0x10000|ordinal))
    start=re.escape(bytes.fromhex('9c60fc'))
    tail=re.escape(bytes.fromhex('8944241c 619dc3'))
    patterns=(
        re.escape(bytes.fromhex('8b442428 8b4c242c'))+push(0)+re.escape(b'\x51\x50')+service(0x74)+add(12),
        push(0)+push(0)+push(1)+push(0xd0)+service(0x72)+add(16),
        re.escape(bytes.fromhex('8b442428 c1e80c 8b4c242c'))+push(0)+re.escape(b'\x51')+push(1)+re.escape(b'\x50')+service(0x61)+add(16),
        re.escape(bytes.fromhex('8b442428 8b4c242c'))+push(0)+push(0)+push(1)+push(0xd0)+re.escape(b'\x51\x50')+service(0x5d)+add(24),
        re.escape(bytes.fromhex('8b5c2428'))+push(0)+push(7)+push(0)+push(-8)+push(1)+push(0xd0)+re.escape(b'\x53')+service(0x60)+add(28),
        service(0x6a), service(0xcf),
        service(0xc1)+re.escape(bytes.fromhex('0f95c0 0fb6c0')),
    )
    spans=[]
    reentry=start+service(6)+re.escape(bytes.fromhex('894c241c 619dc3'))
    m=list(re.finditer(reentry,code))
    need(len(m)==1,'missing/ambiguous reentry shim')
    spans.append(m[0].span())
    for i,body in enumerate(patterns):
        matches=list(re.finditer(start+body+tail,code,re.DOTALL))
        need(len(matches)==1,'missing/ambiguous retirement shim %d'%i)
        spans.append(matches[0].span())
    m=list(re.finditer(start+service(1)+re.escape(bytes.fromhex('895c241c 619dc3')),code))
    need(len(m)==1,'missing current VM shim')
    spans.append(m[0].span())
    begin=start+re.escape(bytes.fromhex('b8d0000000 e800000000 5e'))
    delta=b'(?:\x83\xc6(?P<short>.)|\x81\xc6(?P<long>.{4}))'
    hook=begin+delta+service(0x71)+re.escape(bytes.fromhex('0f93c0 0fb6c0'))+tail
    callback=start+re.escape(bytes.fromhex('5350 68'))+b'(?P<state>.{4})'+re.escape(b'\xe8')+b'(?P<call>.{4})'+add(12)+(
        b'(?:\x83\xf8\x01|\x3d\x01\x00\x00\x00)')+re.escape(bytes.fromhex('7503 619dc3 619dfc'))+(
        b'(?:\x31\xc0|\x33\xc0)(?:\x31\xf6|\x33\xf6)')+service(0xbe)+re.escape(bytes.fromhex('ebf8'))
    matches=list(re.finditer(hook+callback,code,re.DOTALL))
    need(len(matches)==1,'missing/ambiguous retirement page callback')
    m=matches[0]
    d=m.group('short') or m.group('long')
    ip=m.start()+13 # return address of CALL before POP ESI
    callback_start=m.start('state')-6
    need(ip+int.from_bytes(d,'little',signed=True)==callback_start,
         'retirement hook target is not audited page callback')
    spans.append(m.span())
    need(all(b<=c or d<=a for i,(a,b) in enumerate(spans)
             for c,d in spans[i+1:]),'overlapping retirement native services')
    return tuple(spans),m.start('state'),m.start('call')


def display_bridges(code):
    """Locate the exact priority-event, shell-send and completion envelopes."""
    literal=lambda h: re.escape(bytes.fromhex(h))
    dword=b'(.{4})'
    cleanup=b'(?:'+literal('83c408')+b'|'+literal('81c408000000')+b')'
    def one(pattern):
        matches=list(re.finditer(pattern,code,re.DOTALL))
        need(len(matches)==1,'missing or ambiguous display event bridge')
        return matches[0]
    queue=one(literal('9c60fc 8b5c2428 8b54242c b810000000 b90b000000 be')+
              dword+literal('cd2014000100 619dc3'))
    event=one(literal('9c60fc 5253 e8')+dword+cleanup+literal('619dc3'))
    send=one(literal('9c60fc 8b5c2428 cd2005000100 7218 8b54242c 8b442430 b91a040000 be')+
             dword+literal('cd2002001700 0f93c0 0fb6c0 8944241c 619dc3'))
    done=one(literal('9c60fc 0f93c0 0fb6c0 5052 e8')+dword+cleanup+literal('619dc3'))
    arm=one(literal('9c60fc 8b5c2428 8b54242c 8b442430 be')+dword+
            literal('cd203d000100 8974241c 619dc3'))
    cancel=one(literal('9c60fc 8b742428 cd203e000100 619dc3'))
    expiry=one(literal('9c60fc 5352 e8')+dword+cleanup+literal('619dc3'))
    install=one(literal('9c60fc b816000000 be')+dword+
                literal('cd2041000100 0f93c0 0fb6c0 8944241c 619dc3'))
    poll=one(literal('9c60fc 0fb6451d 5053 e8')+dword+cleanup+literal('619df9c3'))
    lock=one(literal('9c58fac3 ff7424049dc3'))
    high=one(literal('8b442404 8b4004 c3 9c60fc cd2006000100 894c241c 619dc3 '
                     '9c60fc cd2001000100 895c241c 619dc3'))
    pte=one(literal('9c60fc 8b442428 c1e80c 8b4c242c 6a00 51 6a01 50 cd2061000100')+
            b'(?:'+literal('83c410')+b'|'+literal('81c410000000')+b')'+literal('8944241c 619dc3'))
    successor=one(literal('9c60fc 8b5c2428 cd203b000100 895c241c 619dc3'))
    spans=[m.span() for m in (successor,queue,event,send,done,arm,cancel,expiry,install,poll,lock,
                              high,pte)]
    callbacks=((queue.start(1),event.start()),(send.start(1),done.start()),
               (arm.start(1),expiry.start()),(install.start(1),poll.start()))
    return spans,callbacks,(event.start(1),done.start(1),expiry.start(1),poll.start(1))


def components(image,profile=OBSERVER):
    data_size=56+profile.state
    h=header(image)
    need(2<=h(0x44)<=4 and h(0x84)==0 and h(0x94) in (0,2),
         'expected direct resident Watcom link (send PALOBRAW.386)')
    objs=[struct.unpack_from('<6I',image,LE+h(0x40)+24*i)
          for i in range(h(0x44))]
    bases=[]; pieces=[]; pages=0
    for i,obj in enumerate(objs):
        size,base,flags,first,count,reserved=obj
        need(size>0 and count==align(size,PAGE)//PAGE and
             base==0x10000+pages*PAGE and first==pages+1 and not reserved,
             'unexpected Watcom object extent/base')
        need(flags==0x2245 if i==0 else flags in (0x2241,0x2243),
             'unexpected resident CODE/CONST/DATA flags')
        bases.append(pages*PAGE)
        pieces.append(bytearray(take(image,h(0x80)+pages*PAGE,size)))
        pages+=count
    need(pages==h(0x14) and (h(0x2c) or PAGE)==
         (objs[-1][0]-PAGE*(objs[-1][4]-1)), 'inconsistent raw page extent')
    need(take(image,LE+h(0x58),h(0x5c)-h(0x58))==
         bytes([len(profile.raw)])+profile.raw+b'\0\0\0','unexpected raw resident name')
    entry=take(image,LE+h(0x5c),h(0x68)-h(0x5c))
    need(len(entry)==10 and entry[:2]==b'\x01\x03' and
         entry[4]==1 and entry[9]==0,'unexpected raw export table')
    ddbobj=u16(entry,2)-1
    ddboff=u32(entry,5)
    need(0<ddbobj<len(objs) and objs[ddbobj][2]==0x2243 and
         ddboff%4==0 and ddboff%PAGE+data_size<=PAGE,
         'raw DDB/state not in resident writable data')
    data=take(pieces[ddbobj],ddboff,data_size)
    control=u32(data,24)
    need(data==ddb(profile.raw,control,0x7fffffff)+bytes(profile.state),'wrong raw DDB/state')
    fix=records(image,h,objs)
    protected=lambda o,pos: o==ddbobj and pos<ddboff+data_size and pos+4>ddboff
    datafix=[r for r in fix if protected(r[0],r[1])]
    need(len(datafix)==1 and datafix[0][:4]==(ddbobj,ddboff+24,7,0),
         'unexpected DDB or state relocation')
    realcontrol=datafix[0][4]
    need(control in (0,realcontrol),'unexpected raw DDB operand')
    control=realcontrol
    code=pieces[0]
    (start,end),states,calls=wrapper(code,control)
    if profile==DISPLAY:
        need(take(code,end,1)==b'\xb8' and take(code,end+5,1)==b'\xc3',
             'missing resident display probe state accessor')
        states+=(end+1,)
        end+=6
    bridges=[(start,end)]
    if profile==PORT:
        span,state,call=audit_port_services(code)
        need(span[1]<=start or span[0]>=end,'port service overlaps wrapper')
        bridges.append(span)
        states+=(state,); calls+=(call,)
    if profile==RETIREMENT:
        retirement_spans,state,call=audit_retirement_services(code)
        need(all(b<=start or a>=end for a,b in retirement_spans),'retirement service overlaps wrapper')
        bridges.extend(retirement_spans)
        states+=(state,); calls+=(call,)
    if profile.memory:
        spans=audit_memory_services(code)
        if profile==MAPPING:
            spans+=audit_mapping_services(code)
        need(all(b<=start or a>=end for a,b in spans),'page service overlaps wrapper')
        if profile in (MAPPING,RETIREMENT):
            need(all(b<=c or d<=a for i,(a,b) in enumerate(spans)
                     for c,d in spans[i+1:]),'overlapping allocation/mapping services')
            bridges.extend(spans)
        need(not any(obj==0 and any(a<pos+4 and pos<b for a,b in spans)
                     for obj,pos,_,_,_ in fix),'relocation inside page service')
    if profile==RETIREMENT:
        need(all(b<=c or d<=a for i,(a,b) in enumerate(bridges)
                 for c,d in bridges[i+1:]),'overlapping retirement control/allocation/service spans')
    bypos={r[1]:r for r in fix if r[0]==0}
    callbacks=()
    if profile==DISPLAY:
        spans,callbacks,dispatch=display_bridges(code)
        bridges.extend(spans)
        need(all(b<=c or d<=a for i,(a,b) in enumerate(bridges)
                 for c,d in bridges[i+1:]),'overlapping display event bridges')
        for pos,target in callbacks:
            need(bypos.get(pos)==(0,pos,7,0,target),'wrong display callback relocation')
        calls+=dispatch
    for pos in states:
        need(bypos.get(pos)==(0,pos,7,ddbobj,ddboff+56) and
             u32(code,pos) in (0,ddboff+56),'missing/wrong wrapper state relocation')
    for pos in calls:
        r=bypos.get(pos)
        if r is None:
            target=pos+4+struct.unpack_from('<i',code,pos)[0]
        else:
            need(r[:4]==(0,pos,8,0),'bad wrapper call relocation')
            target=r[4]
        need(0<=target<len(code) and not any(a<=target<b for a,b in bridges),
             'wrapper call escapes compiler code')
    need(len({(bypos[p][4] if p in bypos else
               p+4+struct.unpack_from('<i',code,p)[0]) for p in calls})==len(calls),
         'wrapper calls must reach distinct code')
    outfix=[]
    for obj,pos,kind,dest,target in fix:
        if protected(obj,pos):
            continue # recreate sole DDB fixup
        need(obj!=0 or not any(pos<b and pos+4>a for a,b in bridges) or
             pos in states or pos in calls or (pos, target) in callbacks,'unrecognized relocation in wrapper')
        need(not (dest==ddbobj and ddboff<=target<ddboff+data_size) or
             (obj==0 and pos in states),'unexpected reference to DDB/state')
        piece=pieces[obj]
        if kind==7:
            need(u32(piece,pos) in (0,target),'unexpected source operand')
            target+=bases[dest]
            p32(piece,pos,target)
            outfix.append((bases[obj]+pos,target))
        else:
            need(obj==dest==0 and pos>0 and (code[pos-1] in (0xe8,0xe9) or
                 (pos>1 and code[pos-2]==0x0f and 0x80<=code[pos-1]<=0x8f)),
                 'unsupported self-relative instruction')
            disp=target-pos-4
            need(struct.unpack_from('<i',code,pos)[0] in (0,disp),
                 'unexpected relative operand')
            struct.pack_into('<i',code,pos,disp)
    pieces[ddbobj][ddboff:ddboff+data_size]=ddb(profile.name,control,0x80000000)+bytes(profile.state)
    off=bases[ddbobj]+ddboff
    outfix.append((off+24,control))
    payload=b''.join(bytes(piece)+(bytes(align(len(piece),PAGE)-len(piece))
                      if i<len(pieces)-1 else b'') for i,piece in enumerate(pieces))
    return Parts(payload,off,control,sorted(outfix),len(code))


def encode_fixups(fixes,pages):
    groups=[bytearray() for _ in range(pages)]
    for pos,dest in fixes:
        need(0<=pos<=pages*PAGE-4 and 0<=dest<pages*PAGE,
             'packed relocation out of range')
        for page in sorted({pos//PAGE,(pos+3)//PAGE}):
            # Wider resident images require the 32-bit internal target form.
            wide=dest>0xffff
            groups[page].extend(struct.pack('<BBhBI' if wide else '<BBhBH',
                                           7,0x10 if wide else 0,pos-page*PAGE,1,dest))
    index=[0]
    for g in groups:
        index.append(index[-1]+len(g))
    return struct.pack('<%dI'%len(index),*index),b''.join(groups)


def emit(image,parts,profile=OBSERVER, *, device_id=0):
    payload,off,control,fixes,_=parts
    pages=align(len(payload),PAGE)//PAGE
    last=len(payload)-(pages-1)*PAGE
    index,fix=encode_fixups(fixes,pages)
    hdr=bytearray(HEADER); hdr[:4]=b'LE\0\0'
    struct.pack_into('<HH',hdr,8,2,4)
    tables=bytearray()
    def append(field,data):
        p32(hdr,field,HEADER+len(tables))
        tables.extend(data)
    append(0x40,struct.pack('<6I',len(payload),0,0x2045,1,pages,0))
    append(0x48,b''.join((i+1).to_bytes(3,'big')+b'\0' for i in range(pages)))
    append(0x58,bytes([len(profile.name)])+profile.name+b'\0\0\0')
    append(0x5c,struct.pack('<BBHBI',1,3,1,3,off)+b'\0\0')
    fixstart=HEADER+len(tables)
    append(0x68,index); append(0x6c,fix)
    append(0x70,b'\0'); append(0x78,b'\0')
    data_start=align(LE+HEADER+len(tables),SECTOR)
    desc=bytes([len(profile.desc)])+profile.desc+b'\0\0\0'
    for field,value in {0x10:0x8020,0x14:pages,0x28:PAGE,0x2c:last,
            0x30:HEADER+len(tables)-fixstart,0x38:fixstart-HEADER,
            0x44:1,0x80:data_start,0x84:pages,0x88:data_start+len(payload),
            0x8c:len(desc),0xc0:0x030a0000|device_id}.items():
        p32(hdr,field,value)
    stub=bytearray(image[:LE])
    length=data_start+len(payload)+len(desc)
    struct.pack_into('<HH',stub,2,length%SECTOR,align(length,SECTOR)//SECTOR)
    prefix=stub+hdr+tables
    return bytes(prefix+bytes(data_start-len(prefix))+payload+desc)


def audit_packed(image,parts,profile=OBSERVER):
    data_size=56+profile.state
    # Reparse emitted metadata and all fixups (not just serialization
    # equality), verify precise payload, loader destinations and wrapper.
    payload,off,control,fixes,code_size=parts
    h=header(image)
    n=align(len(payload),PAGE)//PAGE
    last=len(payload)-(n-1)*PAGE
    obj=struct.unpack_from('<6I',image,LE+h(0x40))
    need(h(0x44)==1 and h(0x14)==h(0x84)==n and h(0xc0)==0x030a0000
         and h(0x94)==0 and h(0x2c)==last and
         obj==(len(payload),0,0x2045,1,n,0),'wrong packed resident object')
    need(h(0x50)==0 and h(0x80)==align(LE+h(0x78)+1,SECTOR) and
         take(image,LE+h(0x70),h(0x80)-LE-h(0x70))==
         bytes(h(0x80)-LE-h(0x70)), 'wrong packed import/padding')
    need(u16(image,4)*SECTOR-((SECTOR-u16(image,2))%SECTOR)==len(image),
         'wrong MZ file size')
    need(take(image,LE+h(0x58),h(0x5c)-h(0x58))==
         bytes([len(profile.name)])+profile.name+b'\0\0\0','wrong packed name')
    need(take(image,LE+h(0x5c),h(0x68)-h(0x5c))==
         struct.pack('<BBHBI',1,3,1,3,off)+b'\0\0','wrong packed export')
    need(take(image,h(0x80),obj[0])==payload,
         'unexpected packed payload')
    need(take(payload,off,data_size)==ddb(profile.name,control,0x80000000)+bytes(profile.state),
         'wrong packed DDB/state')
    need(take(image,h(0x88),h(0x8c))==bytes([len(profile.desc)])+profile.desc+b'\0\0\0',
         'wrong packed description')
    parsed=records(image,h,[obj])
    need(parsed==[(0,p,7,0,t) for p,t in fixes],'wrong packed relocation model')
    for p,t in fixes:
        need(u32(image,h(0x80)+p)==t,'wrong packed operand')
    (_,end),states,_=wrapper(payload[:code_size],control)
    if profile==DISPLAY:
        need(payload[end]==0xb8 and payload[end+5]==0xc3,'wrong packed display state accessor')
        states+=(end+1,)
        _,callbacks,_=display_bridges(payload[:code_size])
        need(all(item in fixes for item in callbacks),'wrong packed display callback')
    if profile==PORT:
        _,state,_=audit_port_services(payload[:code_size])
        states+=(state,)
    if profile==RETIREMENT:
        _,state,_=audit_retirement_services(payload[:code_size])
        states+=(state,)
    need(all((p,off+56) in fixes for p in states),'wrong packed state pointers')
    if profile.memory: audit_memory_services(payload[:code_size])
    if profile==MAPPING: audit_mapping_services(payload[:code_size])
    return len(parsed)


def pack(image,profile=OBSERVER):
    parts=components(image,profile)
    result=emit(image,parts,profile)
    audit_packed(result,parts,profile)
    return result


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    modes=parser.add_mutually_exclusive_group()
    modes.add_argument('--memory',action='store_true',help='audit PALMERAW -> PALMEM')
    modes.add_argument('--backing',action='store_true',help='audit PALBKRAW -> PALBACK')
    modes.add_argument('--display',action='store_true',help='audit PALDSRAW -> PALDISP')
    modes.add_argument('--port',action='store_true',help='audit PALPORAW -> PALPORT')
    modes.add_argument('--retirement',action='store_true',help='audit PALRTRAW -> PALRET')
    modes.add_argument('--mapping',action='store_true',help='audit PALMPRAW -> PALMAP')
    parser.add_argument('input',type=Path)
    parser.add_argument('output',type=Path)
    args=parser.parse_args()
    profile=DISPLAY if args.display else RETIREMENT if args.retirement else MAPPING if args.mapping else PORT if args.port else BACKING if args.backing else MEMORY if args.memory else OBSERVER
    if args.input.resolve()==args.output.resolve():
        parser.error('input and output must differ')
    try:
        args.output.unlink(missing_ok=True)
        image=args.input.read_bytes()
        parts=components(image,profile)
        packed=emit(image,parts,profile)
        count=audit_packed(packed,parts,profile)
        args.output.parent.mkdir(parents=True,exist_ok=True)
        args.output.write_bytes(packed)
        audit_packed(args.output.read_bytes(),parts,profile)
    except (AuditError,OSError,struct.error) as error:
        args.output.unlink(missing_ok=True)
        parser.exit(1,'Observer pack failed: %s; preserve raw linked file for inspection\n'%error)
    print('PASS: %s resident LE, %d pages, %d audited 32-bit relocations'%
          (profile.name.decode(),align(len(parts.payload),PAGE)//PAGE,count))
    print('Built %s (opt-in diagnostic; not a display driver)'%args.output)


if __name__=='__main__':
    main()
