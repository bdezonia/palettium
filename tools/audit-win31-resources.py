#!/usr/bin/env python3
"""Metadata-only Win16 display resource audit. Never emits image or string data."""
import argparse
from collections import Counter
import json
from pathlib import Path
import struct
import sys

from win31_trial_resources import resources

EXPECTED = Path(__file__).resolve().parent.parent / 'windows/win31/resources/reference-vga31.json'


def ident(value):
    if isinstance(value, bytes):
        return value.decode('ascii', errors='backslashreplace')
    return value


def read_at(fmt, data, offset=0):
    if offset < 0 or offset + struct.calcsize(fmt) > len(data):
        raise ValueError('truncated structure')
    return struct.unpack_from(fmt, data, offset)


def dib(data, offset=0, masked=False):
    size, = read_at('<I', data, offset)
    if size == 12:
        w, h, planes, bpp = read_at('<4H', data, offset+4)
        compression, colors = 0, 0
        palette_entry = 3
    elif size == 40:
        w, h, planes, bpp, compression, _, _, _, colors, _ = read_at(
            '<iiHHIIiiII', data, offset+4)
        palette_entry = 4
    else:
        raise ValueError('unsupported DIB header size %d' % size)
    if w <= 0 or h <= 0 or planes != 1 or bpp not in (1, 4, 8, 16, 24, 32):
        raise ValueError('unsupported DIB geometry')
    if masked and h % 2:
        raise ValueError('odd combined icon/cursor height')
    height = h//2 if masked else h
    if compression != 0:
        raise ValueError('compressed DIB not supported in audit')
    if not colors and bpp <= 8:
        colors = 1 << bpp
    if bpp <= 8 and colors > (1 << bpp):
        raise ValueError('invalid palette size')
    stride = ((w*bpp+31)//32)*4
    mask_stride = ((w+31)//32)*4 if masked else 0
    logical = size + colors*palette_entry + height*(stride+mask_stride)
    if offset+logical > len(data):
        raise ValueError('truncated palette or pixel/mask storage')
    return dict(header_size=size, width=w, stored_height=h, height=height,
                planes=planes, bpp=bpp, compression=compression,
                palette_entries=colors, row_stride=stride, mask_stride=mask_stride,
                logical_size=offset+logical)


def group(data, cursor):
    reserved, kind, count = read_at('<3H', data)
    if reserved != 0 or kind != (2 if cursor else 1) or not count:
        raise ValueError('invalid group directory header')
    if 6+count*14 > len(data):
        raise ValueError('truncated group directory')
    entries = []
    for i in range(count):
        p = 6+i*14
        if cursor:
            w,h,planes,bpp,length,child = read_at('<HHHHIH', data, p)
            extra = {}
        else:
            w,h,colors,reserved,planes,bpp,length,child = read_at('<BBBBHHIH', data,p)
            extra = dict(color_count_byte=colors, reserved=reserved)
        entries.append(dict(width=w, height=h, planes=planes, bpp=bpp,
                            declared_bytes=length, child_id=child, **extra))
    return entries


def fonts(data):
    """Three packed Win16 LOGFONT prefixes plus variable ASCIIZ faces."""
    result = []
    offset = 0
    for role in ('OEM_FIXED_FONT', 'ANSI_FIXED_FONT', 'ANSI_VAR_FONT'):
        fields = read_at('<5h8B', data, offset)
        start = offset+18
        end = data.find(b'\0', start, min(len(data), start+32))
        if end < start or end == start:
            raise ValueError('invalid stock font face name')
        face = data[start:end].decode('ascii')
        keys = ('height','width','escapement','orientation','weight',
                'italic','underline','strikeout','charset','out_precision',
                'clip_precision','quality','pitch_and_family')
        result.append(dict(role=role, face=face, **dict(zip(keys, fields))))
        offset = end+1
    return dict(fonts=result, logical_size=offset, zero_tail=not any(data[offset:]))


def describe(typ, name, payload):
    if typ in (1, 2, 3):
        offset = 4 if typ == 1 else 0
        result = dib(payload, offset, typ != 2)
        if typ == 1:
            x,y = read_at('<2H', payload)
            result.update(hotspot_x=x, hotspot_y=y,
                          hotspot_in_bounds=x < result['width'] and y < result['height'])
        return result
    if typ in (12, 14):
        return dict(members=group(payload, typ == 12))
    if typ == b'OEMBIN' and name == b'FONTS':
        return fonts(payload)
    if typ == b'OEMBIN' and name == 1:
        return dict(metric_words=list(read_at('<9H', payload)),
                    candidate_color_slots=[dict(slots=n, size=18+4*n,
                        fits=18+4*n<=len(payload),
                        zero_tail=18+4*n<=len(payload) and not any(payload[18+4*n:]))
                        for n in (19,20,21)])
    if typ == b'OEMBIN' and name == 2:
        count, = read_at('<H', payload)
        return dict(color_count=count, expected_logical_size=2+4*count,
                    count_fits=2+4*count <= len(payload))
    # Custom STRINGS and VERSION are inventoried but NOT dumped.
    return {}


def audit(items):
    out = []
    for (typ,name), (flags,payload) in items.items():
        record = dict(type=ident(typ), id=ident(name), flags=flags,
                      aligned_size=len(payload))
        record['flags_text'] = [
            'MOVEABLE' if flags & 0x10 else 'FIXED',
            'PURE' if flags & 0x20 else 'IMPURE',
            'PRELOAD' if flags & 0x40 else 'LOADONCALL']
        if flags & 0x1000:
            record['flags_text'].append('DISCARDABLE')
        try:
            record.update(describe(typ,name,payload))
        except (ValueError, UnicodeError, struct.error) as exc:
            record['decode_error'] = str(exc)
        if typ in (12,14):
            for member in record.get('members',[]):
                child = items.get((1 if typ==12 else 3,member['child_id']))
                member['child_present'] = child is not None
                member['length_fits_child'] = child is not None and 0 < member['declared_bytes'] <= len(child[1])
        out.append(record)
    return out


def compare(actual, reference):
    fields = ('type','id','flags','aligned_size')
    old = {(r['type'],r['id']):r for r in reference}
    new = {(r['type'],r['id']):r for r in actual}
    common = old.keys() & new.keys()
    return dict(missing=[list(k) for k in old if k not in new],
                extra=[list(k) for k in new if k not in old],
                changed=[dict(type=k[0],id=k[1],fields=[f for f in fields[2:] if old[k][f]!=new[k][f]])
                         for k in old if k in common and any(old[k][f]!=new[k][f] for f in fields[2:])])


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('driver', help='local Win16 NE display driver')
    p.add_argument('--reference', type=Path, default=EXPECTED,
                   help='metadata reference JSON (default: v0199 VGA inventory)')
    a = p.parse_args()
    records = audit(resources(a.driver))
    ref = json.loads(a.reference.read_text())['entries']
    report = dict(resource_count=len(records), types=dict(Counter(str(r['type']) for r in records)),
                  reference_comparison=compare(records,ref), entries=records)
    print(json.dumps(report, indent=2))
    # Different drivers may intentionally differ in identities/flags/sizes.
    # Structural failures are distinguished from comparison differences.
    return int(any('decode_error' in r or r.get('hotspot_in_bounds') is False
                   or r.get('count_fits') is False or
                   any(not m['child_present'] or not m['length_fits_child']
                       for m in r.get('members', [])) for r in records))


if __name__ == '__main__':
    sys.exit(main())
