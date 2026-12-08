#!/usr/bin/env python3
"""Source-level model of the actual 16-bit S3 API thunk.

Checks 32-bit register halves, far call frames, DS/ES pointers, service
parameters, and clobbering by a simulated VDD. Not a MASM/Watcom build
or a VMM execution test.
"""
import pathlib
import re

SRC = pathlib.Path(__file__).resolve().parents[1] / 'windows/win31/pal_s3_vdd_abi.asm'
DATA, SIZE, INITIAL, CODE, LABELS = {}, {}, {}, [], {}
macros, macro, next_off = {}, None, 0x100
for line in SRC.read_text().splitlines():
    line = line.split(';')[0].strip().lower()
    if not line:
        continue
    m = re.fullmatch(r'(\w+) (dw|dd|db) (.+)', line)
    if m:
        name, kind, values = m.groups()
        width = {'db': 1, 'dw': 2, 'dd': 4}[kind]
        dup = re.fullmatch(r'(\d+) dup \((\d+)\)', values)
        vals = [int(dup[2])] * int(dup[1]) if dup else list(map(int,values.split(',')))
        DATA[name], SIZE[name] = next_off, width
        for value in vals:
            for i in range(width):
                INITIAL[next_off+i] = (value >> (8*i)) & 255
            next_off += width
    elif line.endswith(' macro'):
        macro = line.split()[0]; macros[macro] = []
    elif line == 'endm':
        macro = None
    elif macro:
        if line in macros:
            macros[macro].extend(macros[line])
        else:
            macros[macro].append(line)
    elif line in macros:
        CODE.extend(macros[line])
    elif line.endswith(':') or ' proc ' in line:
        LABELS[line.split()[0].rstrip(':')] = len(CODE)
    elif line.startswith(('push','pop','mov ','movzx ','xor ','or ','shl ',
                          'cmp ','jz ','je ','jc ','int ','call ','retf','cld')):
        CODE.append(line)
assert macro is None
assert DATA['fault_selectors'] == DATA['fault_state'] + 6
assert DATA['mode_flags'] == DATA['fault_selectors'] + 28
assert INITIAL[DATA['mode_flags']] == 1
assert all(INITIAL[i] == 0 for i in range(DATA['fault_state'], DATA['mode_flags']))

REGS = ('eax','ecx','edx','ebx','esp','ebp','esi','edi')
SEG = ('ds','es','fs','gs','ss','cs')
CF,ZF,DF = 1,0x40,0x400
DGROUP=0x2000

def num(s):
    return int(s[:-1],16) if s.endswith('h') else int(s)

class CPU:
    def __init__(self):
        self.r = {r: 0x12340000 + (i+1)*0x101 for i,r in enumerate(REGS)}
        self.r.update({r:0x3000+i*0x100 for i,r in enumerate(SEG)})
        self.r['esp']=0x4567f000
        self.flags=0x246 | DF
        self.mem={(DGROUP,i):v for i,v in INITIAL.items()}
        self.calls=[]; self.mode='ok'; self.callbacks=0
    def width(self,a):
        if a.startswith('word ptr '): return 2
        if a in DATA: return SIZE[a]
        if a in REGS: return 4
        if a=='al': return 1
        return 2
    def address(self,a):
        a=a.removeprefix('word ptr ')
        if a.startswith('[bp'):
            return self.r['ss'],(self.get('bp')+int(a[3:-1])) & 65535
        name,_,extra = a.partition('+')
        return self.r['ds'],DATA[name]+(int(extra) if extra else 0)
    def read(self,seg,off,n):
        return sum(self.mem.get((seg,(off+i)&65535),0)<<(8*i) for i in range(n))
    def write(self,seg,off,n,val):
        for i in range(n): self.mem[seg,(off+i)&65535]=(val>>(8*i))&255
    def get(self,a):
        if a in self.r: return self.r[a]
        if a=='al': return self.r['eax']&255
        if 'e'+a in REGS: return self.r['e'+a]&65535
        if a=='dgroup': return DGROUP
        if a.startswith('offset '):
            name=a[7:]; return DATA[name] if name in DATA else LABELS[name]
        if a in DATA or a.startswith(('word ptr ','[bp')):
            seg,off=self.address(a)
            return self.read(seg,off,self.width(a))
        return num(a)
    def put(self,a,v):
        w=self.width(a); v&=(1<<(8*w))-1
        if a in self.r: self.r[a]=v
        elif a=='al': self.r['eax']=(self.r['eax']&~255)|v
        elif 'e'+a in REGS: self.r['e'+a]=(self.r['e'+a]&~65535)|v
        else:
            seg,off=self.address(a)
            self.write(seg,off,w,v)
    def push(self,v,n=2):
        sp=(self.get('sp')-n)&65535;self.put('sp',sp)
        self.write(self.r['ss'],sp,n,v)
    def pop(self,n=2):
        sp=self.get('sp');v=self.read(self.r['ss'],sp,n)
        self.put('sp',sp+n);return v
    def clobber(self):
        for r in REGS+SEG:
            if r not in ('esp','ss','cs'): self.r[r]=0xdeadbeef if r in REGS else 0xaaaa
        self.flags=0x842
    def interrupt(self):
        ax=self.get('ax');self.calls.append(ax)
        if ax==0x1684:
            assert self.get('ebx')==10 and self.get('es')==0 and self.get('edi')==0
            self.clobber()
            self.put('es',0 if self.mode=='no_vdd' else 0x377)
            self.put('di',0x1234)
        elif ax==0x1683:
            assert self.get('ebx')==0
            self.clobber();self.put('bx',0 if self.mode=='no_vm' else 7)
        elif ax in (0x4000,0x4007):
            self.clobber();self.put('al',0x5a)
        else: raise AssertionError(hex(ax))
    def api(self):
        assert self.get('api_entry')==0x03771234 and self.get('ebx')==7
        ax=self.get('eax');self.calls.append(ax)
        if ax==10:
            assert self.get('ds')==DGROUP and self.get('esi')==DATA['fault_state']
            assert self.get('ecx')==307200
            assert self.get('edx')==(DATA['mode_flags']<<16)|DATA['engine_busy']
            assert self.get('es')==self.get('cs') and self.get('edi')==LABELS['restore_callback']
            # Simulate nested VDD entry before the private service returns.
            self.farcall('restore_callback',result=None)
        else: assert ax==13
        self.clobber()
        if self.mode=='carry': self.flags|=CF
        else: self.flags&=~CF
    def run(self,label):
        pc=LABELS[label]
        for _ in range(300):
            line=CODE[pc];pc+=1
            op,_,a=line.partition(' ')
            if op=='push': self.push(self.get(a),self.width(a))
            elif op=='pop': self.put(a,self.pop(self.width(a)))
            elif op=='pushfd': self.push(self.flags,4)
            elif op=='popfd': self.flags=self.pop(4)
            elif op=='pushad':
                sp=self.get('esp')
                for r in REGS: self.push(sp if r=='esp' else self.get(r),4)
            elif op=='popad':
                for r in reversed(REGS):
                    val=self.pop(4)
                    if r!='esp': self.put(r,val)
            elif op=='cld': self.flags&=~DF
            elif op in ('mov','movzx','xor','or','cmp','shl'):
                dst,src=map(str.strip,a.split(','))
                x,y=self.get(dst),self.get(src)
                if op in ('mov','movzx'): self.put(dst,y)
                else:
                    n={'xor':x^y,'or':x|y,'cmp':x-y,'shl':x<<y}[op]
                    if op!='cmp': self.put(dst,n)
                    mask=(1<<(8*self.width(dst)))-1
                    self.flags=(self.flags&~(ZF|CF)) | (ZF if not n&mask else 0)
            elif op in ('jz','je','jc'):
                if self.flags & (CF if op=='jc' else ZF): pc=LABELS[a]
            elif op=='int':
                assert a=='2fh';self.interrupt()
            elif op=='call':
                if a=='dword ptr api_entry': self.api()
                else:
                    assert a=='_pal_s3_vdd_restore_event'
                    assert self.get('ds')==DGROUP and not self.flags&DF
                    self.callbacks+=1;self.clobber()
            elif op=='retf': return self.pop(),self.pop()
            else: raise AssertionError(line)
        raise AssertionError('runaway')
    def farcall(self,label,arg=None,result=0):
        saved=dict(self.r);flags=self.flags
        if arg is not None: self.push(arg)
        self.push(0x4578);self.push(0x1234)
        assert self.run(label)==(0x1234,0x4578)
        if arg is not None: assert self.pop()==arg
        if result is not None:
            saved['eax']=(saved['eax']&~65535)|result
        assert self.r==saved, (label,self.r,saved)
        assert self.flags==flags, (label,hex(self.flags),hex(flags))

for fault,calls in [('no_vdd',[0x1684]),('no_vm',[0x1684,0x1683])]:
    c=CPU();c.mode=fault;c.farcall('_pal_s3_vdd_lookup',result=0)
    assert c.calls==calls
c=CPU()
c.farcall('_pal_s3_vdd_lookup',result=1)
c.farcall('_pal_s3_vdd_assist',arg=1,result=0x5a)
c.farcall('_pal_s3_vdd_register',result=1)
c.farcall('_pal_s3_vdd_capture',arg=0,result=None)
assert c.read(DGROUP,DATA['mode_flags'],2)==1
c.farcall('_pal_s3_vdd_capture',arg=1,result=None)
assert c.read(DGROUP,DATA['mode_flags'],2)==3
c.farcall('_pal_s3_vdd_capture',arg=0,result=None)
assert c.read(DGROUP,DATA['mode_flags'],2)==1
c.mode='carry'
c.farcall('_pal_s3_vdd_register',result=0)
c.farcall('_pal_s3_vdd_assist',arg=0,result=0x5a)
assert c.calls==[0x1684,0x1683,0x4000,10,13,13,13,10,0x4007]
assert c.callbacks==2
print('PASS: S3 private ABI source model, full register halves, nested callback, far return and retained state')
