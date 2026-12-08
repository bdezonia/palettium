#!/usr/bin/env python3
"""Synthetic, original resource metadata tests (no donor files required)."""
import importlib.util
import json
from pathlib import Path
import struct
import sys
import unittest
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
spec = importlib.util.spec_from_file_location('audit', ROOT/'tools/audit-win31-resources.py')
a = importlib.util.module_from_spec(spec)
spec.loader.exec_module(a)


def dib(w,h,bpp,masked=False):
    stride = ((w*bpp+31)//32)*4
    mask = ((w+31)//32)*4 if masked else 0
    colors = 1<<bpp if bpp<=8 else 0
    return (struct.pack('<IiiHHIIiiII',40,w,h*(2 if masked else 1),1,bpp,0,0,0,0,0,0)
            + bytes(colors*4+h*(stride+mask)))


class Tests(unittest.TestCase):
    def test_bitmap(self):
        p = dib(13,17,4)
        d = a.dib(p+bytes(8))
        self.assertEqual((d['width'],d['height'],d['row_stride'],d['logical_size']),(13,17,8,len(p)))
        with self.assertRaises(ValueError): a.dib(p[:-1])
        core = struct.pack('<I4H',12,8,8,1,1)+bytes(6+32)
        self.assertEqual(a.dib(core)['palette_entries'],2)

    def test_cursor_and_group(self):
        p = struct.pack('<HH',3,4)+dib(32,32,1,True)
        g = struct.pack('<3H4HIH',0,2,1,32,64,1,1,len(p),7)
        result=a.audit({(1,7):(0x40,p),(12,32512):(0x40,g)})
        self.assertTrue(result[0]['hotspot_in_bounds'])
        self.assertEqual(result[0]['height'],32)
        self.assertEqual(result[0]['logical_size'],len(p))
        self.assertTrue(result[1]['members'][0]['child_present'])
        self.assertTrue(result[1]['members'][0]['length_fits_child'])
        self.assertFalse(a.audit({(12,32512):(0x40,g)})[0]['members'][0]['child_present'])
        self.assertIn('decode_error',a.audit({(12,32512):(0x40,g[:-1])})[0])

    def test_icon_group(self):
        p = dib(32,32,4,True)
        q = dib(32,32,1,True)
        g = struct.pack('<3H',0,1,2)+struct.pack('<BBBBHHIH',32,32,16,0,1,4,len(p),12)+struct.pack('<BBBBHHIH',32,32,2,0,1,1,len(q),13)
        r = a.audit({(3,12):(0x1050,p),(3,13):(0x1050,q),(14,32513):(0x1050,g)})
        self.assertEqual([m['bpp'] for m in r[2]['members']],[4,1])
        self.assertEqual(r[0]['flags_text'],['MOVEABLE','IMPURE','PRELOAD','DISCARDABLE'])

    def test_font_and_config(self):
        prefix=struct.pack('<5h8B',12,0,0,0,400,0,0,0,0,0,0,0,0)
        p=b''.join(prefix+n+b'\0' for n in (b'Terminal',b'Courier',b'Sans'))
        r=a.fonts(p+bytes(5))
        self.assertEqual(r['logical_size'],len(p))
        self.assertTrue(r['zero_tail'])
        self.assertEqual(r['fonts'][1]['face'],'Courier')
        self.assertEqual(r['fonts'][2]['weight'],400)
        with self.assertRaises(ValueError): a.fonts(p[:-1])
        self.assertTrue(a.describe(b'OEMBIN',1,bytes(112))['candidate_color_slots'][2]['zero_tail'])
        self.assertTrue(a.describe(b'OEMBIN',2,struct.pack('<H',2)+bytes(8))['count_fits'])

    def test_ne_parser_integration(self):
        # Original miniature NE table: one bitmap, shift 4, aligned payload.
        payload=dib(8,8,1)
        self.assertEqual(len(payload),80)
        data=bytearray(256+len(payload))
        data[0:2]=b'MZ'
        struct.pack_into('<I',data,60,64)
        data[64:66]=b'NE'
        struct.pack_into('<HH',data,64+36,64,88)
        struct.pack_into('<H',data,128,4)
        struct.pack_into('<HHI',data,130,0x8002,1,0)
        struct.pack_into('<6H',data,138,16,5,0x70,0x8000|32754,0,0)
        data[256:]=payload
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/'TEST.DRV'
            path.write_bytes(data)
            records=a.audit(a.resources(path))
        self.assertEqual(len(records),1)
        self.assertEqual((records[0]['id'],records[0]['flags'],records[0]['height']),(32754,0x70,8))

    def test_inventory_and_comparison(self):
        ref=json.loads(a.EXPECTED.read_text())['entries']
        self.assertEqual(len(ref),80)
        self.assertEqual(len({(r['type'],r['id']) for r in ref}),80)
        self.assertEqual({r['id'] for r in ref if r['type']==2},set(range(32734,32768)))
        self.assertEqual(a.compare(ref,ref),dict(missing=[],extra=[],changed=[]))
        r=[dict(x) for x in ref]
        r[0]['flags'] ^= 0x40
        r.pop()
        self.assertEqual(len(a.compare(r,ref)['missing']),1)
        self.assertEqual(a.compare(r,ref)['changed'][0]['fields'],['flags'])
        self.assertEqual(a.describe(b'STRINGS',1000,b'private string'),{})


if __name__ == '__main__':
    unittest.main()
