#!/usr/bin/env python3
"""Audit Win16 map extents, not the correctness of generated far calls."""
import argparse
import pathlib
import re
import sys

ROW = re.compile(r'^\s*(\S+)\s+CODE\s+\S+\s+([0-9a-f]+):([0-9a-f]+)\s+([0-9a-f]+)\s*$', re.I)


def inspect_map(text, require_diag=False, require_hook=False, require_init=False,
                large_model=False, min_free=0):
    if not 0 <= min_free < 65536:
        raise ValueError('invalid minimum free code bytes')
    rows = {}
    groups = {}
    for line in text.splitlines():
        m = ROW.match(line)
        if not m:
            continue
        name, seg, offset, size = m.groups()
        seg, offset, size = (int(x, 16) for x in (seg, offset, size))
        if name in rows or not seg or offset + size > 65536:
            raise ValueError('invalid code row: ' + line.strip())
        rows[name] = (seg, offset, size)
        groups.setdefault(seg, []).append((offset, offset + size, name))
    if large_model:
        if require_diag or require_init:
            raise ValueError('legacy compact-model sections not required in large model')
        # Module-named segments are emitted by the large-code compiler.
        # A library _TEXT may still exist, but it is not a primary segment.
        names = {name.lower(): row for name, row in rows.items()}
        for name in ('rgfx_text', 'palddi_text'):
            if name not in names or not names[name][2]:
                raise ValueError('missing large-model module ' + name)
        if len(groups) < 2:
            raise ValueError('expected multiple physical code segments')
        main = None
    else:
        if '_TEXT' not in rows or rows['_TEXT'][1] != 0:
            raise ValueError('missing primary _TEXT at offset zero')
        main = rows['_TEXT'][0]
    for name, required in [('PALDIAG_TEXT', require_diag), ('PALHOOK_CODE', require_hook),
                           ('PALINIT_TEXT', require_init)]:
        if name not in rows:
            if required:
                raise ValueError('missing ' + name)
        elif rows[name][0] == main or not rows[name][2]:
            raise ValueError(name + ' must be nonempty and outside primary segment')
    sizes = {}
    for seg, ranges in sorted(groups.items()):
        end = 0
        for lo, hi, name in sorted(ranges):
            if lo < end and hi > lo:
                raise ValueError('overlapping code rows at ' + name)
            end = max(end, hi)
        sizes[seg] = end
        if 65536 - end < min_free:
            raise ValueError('code segment %04X has %d free bytes; need %d' %
                             (seg, 65536 - end, min_free))
    return main, sizes


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('map', type=pathlib.Path)
    p.add_argument('--require-diag', action='store_true')
    p.add_argument('--require-hook', action='store_true')
    p.add_argument('--require-init', action='store_true')
    p.add_argument('--large-model', action='store_true')
    p.add_argument('--min-free', type=int, default=0,
                   help='fail if any physical code segment has less free space')
    a = p.parse_args()
    try:
        primary, sizes = inspect_map(a.map.read_text(), a.require_diag, a.require_hook, a.require_init,
                                     a.large_model, a.min_free)
    except (OSError, ValueError) as exc:
        sys.exit('FAIL: Win16 segment map: ' + str(exc))
    for seg, size in sizes.items():
        free = 65536 - size
        print('Win16 code segment %04X%s: %d bytes, %d free' %
              (seg, ' (primary)' if seg == primary else '', size, free))
        if free < 4096:
            print('WARNING: code segment %04X has less than 4 KiB headroom' % seg)
    print('PASS: Win16 code-segment map layout')


if __name__ == '__main__':
    main()
