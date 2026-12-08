#!/usr/bin/env python3
"""Independent checks of original Win16 resource generation and binding audit."""
import importlib.util
import json
from pathlib import Path
import struct
import sys
import tempfile
import subprocess
from collections import defaultdict
import unittest

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))

def load(name):
    spec=importlib.util.spec_from_file_location(name,ROOT/'tools'/name)
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    return module

g=load('generate-win31-resources.py')
a=load('audit-win31-resources.py')


def unpack_res(data):
    # Independently parse Win16 RES stream, reject surplus/truncation.
    pos=0;out={}
    def ident():
        nonlocal pos
        if data[pos]==255:
            val=struct.unpack_from('<H',data,pos+1)[0];pos+=3
        else:
            end=data.index(0,pos);val=data[pos:end];pos=end+1
        return val
    while pos<len(data):
        key=(ident(),ident())
        f,n=struct.unpack_from('<HI',data,pos);pos+=6
        assert key not in out and n and pos+n<=len(data)
        out[key]=(f,data[pos:pos+n]);pos+=n
    return out


def unpack_rows(p,w,h,d):
    stride=((w*d+31)//32)*4
    rows=[]
    for y in reversed(range(h)):
        row=p[y*stride:(y+1)*stride]
        rows.append([(row[x*d//8]>>(8-d-x*d%8))&((1<<d)-1) for x in range(w)])
    return rows


def image(p,t):
    offset=4 if t==1 else 0
    m=a.dib(p,offset,t!=2)
    start=offset+m['header_size']+m['palette_entries']*(3 if m['header_size']==12 else 4)
    size=m['row_stride']*m['height']
    xor=unpack_rows(p[start:start+size],m['width'],m['height'],m['bpp'])
    mask=unpack_rows(p[start+size:],m['width'],m['height'],1) if t!=2 else None
    return m,xor,mask


def synthetic_ne(items):
    # Original fixture with real NE table, named OEMBIN IDs and padding.
    # It exercises the verification path without pretending to be WRC.
    types=defaultdict(list)
    for (typ,name),(flags,payload) in items.items():
        types[typ].append((name,flags,payload))
    tab=bytearray(struct.pack('<H',4))
    strings=bytearray()
    pending=[]
    data=bytearray(4096)
    def ident(value,pos):
        if isinstance(value,int):return value|0x8000
        pending.append((pos,len(strings)))
        strings.extend(bytes((len(value),))+value)
        return 0
    for typ,entries in types.items():
        tab.extend(struct.pack('<HHI',ident(typ,len(tab)),len(entries),0))
        for name,flags,payload in entries:
            offset=len(data)//16
            size=(len(payload)+15)//16
            data.extend(payload+bytes(size*16-len(payload)))
            tab.extend(struct.pack('<6H',offset,size,flags,ident(name,len(tab)+6),0,0))
    tab.extend(bytes(2))
    for pos,relative in pending:struct.pack_into('<H',tab,pos,len(tab)+relative)
    tab.extend(strings)
    assert 128+len(tab)<=4096
    data[:2]=b'MZ';struct.pack_into('<I',data,60,64);data[64:66]=b'NE'
    struct.pack_into('<HH',data,64+36,64,64+len(tab))
    data[128:128+len(tab)]=tab
    return data


class Tests(unittest.TestCase):
    def setUp(self):
        self.items=g.create('PET4K31')

    def test_inventory_and_geometry(self):
        ref=json.loads(g.PROFILE.read_text())['entries']
        actual={(r['type'],r['id']):r for r in a.audit(self.items)}
        self.assertEqual(len(actual),78)
        self.assertEqual(set(actual),{(r['type'],r['id']) for r in ref})
        for r in ref:
            b=actual[r['type'],r['id']]
            self.assertNotIn('decode_error',b)
            for k in ('flags','width','height','bpp','header_size','logical_size','hotspot_x','hotspot_y'):
                if k in r:self.assertEqual(b[k],r[k],(r['id'],k))
            for m in b.get('members',[]):
                self.assertTrue(m['child_present'] and m['length_fits_child'])
                key=(1 if r['type']==12 else 3,m['child_id'])
                self.assertEqual(m['declared_bytes'],len(self.items[key][1]))
                c=actual[key]
                self.assertEqual(m['width'],c['width'])
                self.assertEqual(m['height'],c['stored_height'] if key[0]==1 else c['height'])

    def test_pixels(self):
        for (t,n),(f,p) in self.items.items():
            if t not in (1,2,3):continue
            m,xor,mask=image(p,t)
            colors={v for row in xor for v in row}
            self.assertGreaterEqual(len(colors),2,(t,n))
            if mask:
                self.assertEqual({v for row in mask for v in row},{0,1})
                self.assertTrue(all(x==0 for xr,mr in zip(xor,mask) for x,v in zip(xr,mr) if v))
            if t==1:
                x,y=struct.unpack_from('<HH',p)
                self.assertEqual(mask[y][x],0,('hotspot',n))
        # Each public cursor has a different independently generated shape.
        self.assertEqual(len({p[4:] for (t,n),(f,p) in self.items.items() if t==1}),11)
        # All four control state strips contain distinct images.
        _,pixels,_=image(self.items[2,32759][1],2)
        for y in (0,13):
            cells={tuple(tuple(row[x:x+14]) for row in pixels[y:y+13]) for x in range(0,56,14)}
            self.assertEqual(len(cells),4)
        for group in (32513,32514,32515,32516):
            e=next(r for r in json.loads(g.PROFILE.read_text())['entries'] if r['type']==14 and r['id']==group)
            for m in e['members']:
                _,rows,_=image(self.items[3,m['child_id']][1],3)
                self.assertLess(max(max(row) for row in rows),m['color_count_byte'])

    def test_oembin(self):
        config=self.items[b'OEMBIN',1][1]
        self.assertEqual(len(config),102)
        self.assertEqual(struct.unpack_from('<9H',config),(17,17,2,2,1,1,0,1,1))
        f=a.fonts(self.items[b'OEMBIN',b'FONTS'][1])
        self.assertEqual(f['logical_size'],76)
        self.assertEqual([v['face'] for v in f['fonts']],['Terminal','Courier','Helv'])
        colors=self.items[b'OEMBIN',2][1]
        self.assertEqual(len(colors),194)
        self.assertEqual(struct.unpack_from('<H',colors)[0],48)

    def test_res_and_verification(self):
        other=g.create('PS3T6431')
        self.assertEqual(g.encode(self.items),g.encode(g.create('PET4K31')))
        self.assertEqual(unpack_res(g.encode(self.items)),self.items)
        self.assertEqual({k for k in self.items if self.items[k]!=other[k]},{(16,1)})
        padded={k:(f,p+bytes((-len(p))%16)) for k,(f,p) in self.items.items()}
        g.verify(self.items,padded)
        for bad in ({},dict(padded,**{})):
            if bad:
                f,p=bad[2,32759];bad[2,32759]=(f^0x10,p)
            with self.assertRaises(ValueError):g.verify(self.items,bad)
        corrupt=dict(padded);f,p=corrupt[2,32759]
        corrupt[2,32759]=(f,p[:-1]+b'\x01')
        with self.assertRaises(ValueError):g.verify(self.items,corrupt)

    def test_ne_binding_oracle(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);drv=root/'TEST.DRV';res=root/'TEST.RES'
            drv.write_bytes(synthetic_ne(self.items))
            command=[sys.executable,str(ROOT/'tools/generate-win31-resources.py')]
            p=subprocess.run(command+['--output',str(res),'--verify',str(drv)],
                             capture_output=True,text=True)
            self.assertEqual(p.returncode,0,p.stderr)
            self.assertEqual(unpack_res(res.read_bytes()),self.items)
            bad=dict(self.items)
            f,p=bad[2,32759]
            bad[2,32759]=(f,p[:-1]+bytes((p[-1]^1,)))
            drv.write_bytes(synthetic_ne(bad))
            p=subprocess.run(command+['--verify',str(drv)],capture_output=True)
            self.assertNotEqual(p.returncode,0)

    def test_version(self):
        p=self.items[16,1][1]
        n,value_len=struct.unpack_from('<HH',p)
        self.assertEqual(n,len(p));self.assertEqual(value_len,52)
        self.assertEqual(p[4:20],b'VS_VERSION_INFO\0')
        self.assertEqual(struct.unpack_from('<I',p,20)[0],0xFEEF04BD)
        self.assertIn(b'PET4K31.DRV\0',p);self.assertIn(b'Palettium\0',p)


if __name__=='__main__':unittest.main()
