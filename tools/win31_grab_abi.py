#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Read-only Win16 grabber ABI inventory. Never load or execute the module."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile


def read_ne(data):
    def block(pos, count):
        if pos < 0 or count < 0 or pos+count > len(data):
            raise ValueError("invalid NE range")
        return data[pos:pos+count]

    def word(pos, count=2):
        return int.from_bytes(block(pos, count), 'little')

    ne = word(60, 4)
    if block(0, 2) != b'MZ' or block(ne, 2) != b'NE':
        raise ValueError("expected an unpacked Win16 NE module")
    shift = word(ne+50) or 9
    if shift > 16 or word(ne+28) > 255:
        raise ValueError("unsupported segment layout")
    names = {}
    desc = []
    for p, limit in [(ne+word(ne+38), ne+word(ne+40)),
                     (word(ne+44, 4), word(ne+44, 4)+word(ne+32))]:
        while p < limit:
            size = word(p, 1)
            if not size:
                break
            if p+size+3 > limit:
                raise ValueError("truncated name table")
            name = block(p+1, size).decode('ascii', 'replace')
            name = ''.join(c if c.isprintable() else '?' for c in name)
            number = word(p+1+size)
            if number:
                names[number] = name.upper()
            else:
                desc.append(name)
            p += size+3
    p = ne+word(ne+4)
    end = p+word(ne+6)
    number = 1
    exports = {}
    segments = {}
    while p < end:
        n = word(p, 1)
        if not n:
            break
        kind = word(p+1, 1)
        p += 2
        if not kind:
            number += n
            continue
        width = 6 if kind == 255 else 3
        if p+n*width > end:
            raise ValueError("truncated entry bundle")
        for _ in range(n):
            flags = word(p, 1)
            seg = word(p+3, 1) if kind == 255 else kind
            off = word(p+width-2)
            if flags & 1 and kind != 254:
                if not 1 <= seg <= word(ne+28):
                    raise ValueError("bad entry segment")
                h = ne+word(ne+34)+8*(seg-1)
                if not word(h) or word(h+4) & 9:
                    raise ValueError("unsupported code segment")
                if seg not in segments:
                    segments[seg] = block(word(h) << shift, word(h+2) or 65536)
                if off >= len(segments[seg]):
                    raise ValueError("bad entry offset")
                exports[number] = (names.get(number, '?'), seg, off)
            p += width
            number += 1
    if not exports or len(exports) > 64:
        raise ValueError("expected a small exported grabber interface")
    return desc, exports, segments


def decode(path, start):
    # Decode from each real entry. Follow direct branches, fall through calls,
    # never scan raw bytes for CA/CB or infer return sizes from adjacent code.
    listing = subprocess.check_output([
        'objdump','-D','-z','-b','binary','-mi8086','-Mintel',
        '--insn-width=16','--start-address='+str(start),str(path)],
        env=dict(os.environ, LC_ALL='C'), text=True)
    code = {}
    for line in listing.splitlines():
        cols = line.split('\t')
        if len(cols) != 3 or not cols[0].strip().endswith(':'):
            continue
        pc = int(cols[0].strip()[:-1],16)
        code[pc] = (pc+len(cols[1].split()), cols[2].strip())
    return code


def inspect(path, start):
    size = path.stat().st_size
    code = decode(path, start)
    extra = 0
    errors = []
    seen, pops, far, args, fields = set(), set(), set(), set(), set()
    todo = [start]
    while todo:
        pc = todo.pop()
        if pc in seen:
            continue
        seen.add(pc)
        # Optimizers can branch to an earlier common epilogue. Start a
        # fresh decode at the actual target, never at a guessed boundary.
        if len(seen)>4096:
            errors.append('instruction limit')
            break
        if pc not in code and 0 <= pc < size and extra < 32:
            extra += 1
            for addr, decoded in decode(path, pc).items():
                if addr in code:
                    break
                code[addr] = decoded
        if pc not in code:
            errors.append('unresolved target %#x' % pc)
            continue
        after, ins = code[pc]
        op, _, rest = ins.partition(' ')
        rest = rest.strip()
        if op == 'retf':
            pops.add(int(rest or '0',0))
            continue
        if op in ('ret','iret','(bad)','hlt','.byte','ljmp') or not op:
            errors.append('%#x %s' % (pc, ins))
            continue
        if op.startswith(('j','loop')):
            if re.fullmatch('0x[0-9a-f]+',rest):
                todo.append(int(rest,16))
            else:
                errors.append('%#x %s' % (pc, ins))
            if op == 'jmp':
                continue
        todo.append(after)
        for offset in re.findall(r'\[bp\+(0x[0-9a-f]+)\]',rest):
            value = int(offset,16)
            if value >= 6:
                args.add(value)
                if op in ('lds','les','lfs','lgs'):
                    far.add(value)
        for offset in re.findall(r'\[si\+(0x[0-9a-f]+)\]',rest):
            fields.add(int(offset,16))
    def fmt(values):
        return ','.join(map(str,sorted(values))) or '-'
    return ('pop='+fmt(pops)+' BP+='+fmt(args)+' farBP+='+fmt(far)+
            (' partial' if errors or len(pops)!=1 else '')+
            (' ['+', '.join(errors[:3])+']' if errors else ''),fmt(fields))


def main(path):
    raw = Path(path).read_bytes()
    desc, exports, segments = read_ne(raw)
    print('Palettium v0352 /', ' / '.join(desc))
    print('Byte counts and offsets in decimal. Partial = unresolved control flow or returns.')
    ref = Path(__file__).resolve().parents[1]/'docs/v0351-vga-grabber-exports.txt'
    expected = {int(n):name for n,name in re.findall(
        r'^ *(\d+) 03 (\w+)$',ref.read_text(),re.M)}
    actual = {i:e[0] for i,e in exports.items()}
    print('v0351 names and ordinals:', 'MATCH' if actual == expected else 'DIFFER')
    with tempfile.TemporaryDirectory() as d:
        for seg, code in segments.items():
            (Path(d)/str(seg)).write_bytes(code)
        for i,(name,seg,off) in exports.items():
            result, fields = inspect(Path(d)/str(seg),off)
            print('%2d %-22s %s' % (i,name,result))
            if name in ('PAINTSCREEN','SETPAINTFNT','GETDISPLAYUPD','UPDATESCREEN'):
                print('   SI-relative candidates (untyped):',fields)


if __name__ == '__main__':
    if len(sys.argv)!=2:
        sys.exit('usage: python3 tools/win31_grab_abi.py /path/to/VGA.3GR')
    try:
        main(sys.argv[1])
    except (OSError,ValueError,subprocess.CalledProcessError) as exc:
        sys.exit('Cannot inspect grabber: '+str(exc))
