#!/usr/bin/env python3
"""Narrow LE audit for PALPROBE/PALSYSVM/PALLIFE/PALQUERY/PALMARK, not a general VxD validator."""
# SPDX-License-Identifier: Apache-2.0
import argparse
import struct
from pathlib import Path


class AuditError(ValueError):
    pass


def need(ok, message):
    if not ok:
        raise AuditError(message)


LIFE_TEXT = b'PALLIFE v0228: system and DOS VM lifecycle PASS\0'


def audit_life_control(read, query=False):
    """Audit the small wrapper's instruction shape, not C relocations."""
    cursor = 0
    state_operands = []
    call_operands = []

    def take(n):
        nonlocal cursor
        value = read(cursor, n)
        cursor += n
        return value

    def exact(*options):
        n = len(options[0])
        need(take(n) in options, 'unexpected lifecycle wrapper instruction')

    def cmp_eax(value):
        opcode = take(1)
        if opcode == b'\x83':
            exact(bytes((0xf8, value)))
        elif opcode == b'\x3d':
            exact(bytes((value, 0, 0, 0)))
        elif opcode == b'\x81':
            exact(bytes((0xf8, value, 0, 0, 0)))
        else:
            raise AuditError('wrong lifecycle message/result compare')

    def add_esp(value):
        add = take(1)
        if add == b'\x81':
            exact(bytes((0xc4, value, 0, 0, 0)))
        else:
            need(add == b'\x83', 'wrong lifecycle stack adjustment')
            exact(bytes((0xc4, value)))

    def branch(op):
        b = take(2)
        need(b[0] == op and b[1] < 128, 'wrong lifecycle branch')
        return cursor + b[1]

    exact(b'\x9c\x60\xfc\x53')
    cmp_eax(1)
    no_query = branch(0x75)
    exact(b'\xcd\x20\x03\x00\x01\x00')
    exact(b'\x89\xda', b'\x8b\xd3')
    exact(b'\xb8\x01\0\0\0')
    args = branch(0xeb)
    need(cursor == no_query, 'bad lifecycle query target')
    exact(b'\x31\xd2', b'\x33\xd2')
    need(cursor == args, 'bad lifecycle argument path')
    exact(b'\x8b\x1c\x24\x52\x53\x50\x68')
    state_operands.append(cursor)
    take(4)  # PAL_STATE linear address loader relocation
    exact(b'\xfc\xe8')
    call_operands.append(cursor)
    take(4)  # near C call displacement/fixup
    add_esp(16)
    exact(b'\x5b')
    cmp_eax(1)
    fail = branch(0x74)
    cmp_eax(2)
    ok = branch(0x75)
    if query:
        exact(b'\xb8\x2f\x00\x00\x00\xe8\0\0\0\0')
        base = cursor
        exact(b'\x5e')
        add = take(1)
        if add == b'\x83':
            exact(b'\xc6')
            delta = int.from_bytes(take(1), 'little', signed=True)
        else:
            need(add == b'\x81', 'missing relative query callback address')
            exact(b'\xc6')
            delta = int.from_bytes(take(4), 'little', signed=True)
        exact(b'\xcd\x20\x41\x00\x01\x00')
        need(branch(0x72) == fail, 'hook failure must use init failure return')
    else:
        for reg in (0xc0, 0xd2, 0xf6, 0xff):
            exact(bytes((0x31, reg)), bytes((0x33, reg)))
        exact(b'\xe8')
        need(int.from_bytes(take(4), 'little') == len(LIFE_TEXT),
             'wrong lifecycle message pointer')
        exact(LIFE_TEXT)
        exact(b'\x59\xcd\x20\x04\x00\x17\x00')
    need(cursor == ok, 'wrong lifecycle success target')
    exact(b'\x61\x9d\xf8\xc3')
    need(cursor == fail, 'wrong lifecycle failure target')
    exact(b'\x61\x9d\xf9\xc3')
    if query:
        need(cursor == base + delta, 'hook target is not audited callback')
        exact(b'\x9c\x60\xfc\x55\x53\x68')
        state_operands.append(cursor)
        take(4) # state pointer
        exact(b'\xe8')
        call_operands.append(cursor)
        take(4) # C reply displacement/fixup
        add_esp(12)
        exact(b'\x85\xc0')
        chain = branch(0x74)
        exact(b'\x61\x9d\xf8\xc3')
        need(cursor == chain, 'wrong query chain target')
        exact(b'\x61\x9d\xf9\xc3')
    return cursor, tuple(state_operands), tuple(call_operands)



MARK_GOOD = b'PALMARK v0230: system VM match\0'
MARK_BAD = b'PALMARK v0230: system VM mismatch\0'


def audit_marker_control(read):
    """All operands are literal or local; verify the two DOS markers."""
    cursor = 0

    def take(n):
        nonlocal cursor
        value = read(cursor, n)
        cursor += n
        return value

    def exact(*options):
        need(take(len(options[0])) in options, 'unexpected marker instruction')

    def branch(op):
        b = take(2)
        need(b[0] == op and b[1] < 128, 'wrong marker branch')
        return cursor + b[1]

    def local_text(expected):
        exact(b'\xe8')
        need(int.from_bytes(take(4), 'little') == len(expected),
             'bad marker text pointer')
        exact(expected)
        exact(b'\x5e')

    exact(b'\x9c\x60\xfc')
    cmp = take(1)
    if cmp == b'\x83':
        exact(b'\xf8\x01')
    elif cmp == b'\x3d':
        exact(b'\x01\0\0\0')
    else:
        need(cmp == b'\x81', 'wrong marker control gate')
        exact(b'\xf8\x01\0\0\0')
    run = branch(0x74)
    exact(b'\x61\x9d\xf8\xc3')
    need(cursor == run, 'non-Device_Init enters marker path')
    exact(b'\x53\xcd\x20\x03\x00\x01\x00')
    exact(b'\x3b\x1c\x24')
    exact(b'\x5a')
    bad = branch(0x75)
    exact(b'\x85\xdb')
    need(branch(0x74) == bad, 'zero system handle must fail')
    local_text(MARK_GOOD)
    end = branch(0xeb)
    need(cursor == bad, 'wrong mismatch marker target')
    local_text(MARK_BAD)
    need(cursor == end, 'wrong termination target')
    exact(b'\x31\xc0', b'\x33\xc0')
    exact(b'\xcd\x20\xbe\x00\x01\x00')
    exact(b'\x61\x9d\xf9\xc3')
    return cursor


def audit(image, stamp=False, system_vm=False, lifecycle=False, query=False, marker=False):
    need(sum((system_vm,lifecycle,query,marker)) <= 1, "conflicting probe types")
    data = bytearray(image)

    def take(pos, size):
        need(0 <= pos <= len(data) and 0 <= size <= len(data) - pos,
             'truncated or invalid LE offset')
        return data[pos:pos + size]

    def num(pos, size):
        return int.from_bytes(take(pos, size), 'little')

    need(take(0, 2) == b'MZ', 'not an MZ executable')
    le = num(0x3c, 4)
    need(take(le, 4) == b'LE\0\0', 'expected little-endian LE, not NE/LX')
    take(le, 0xc4)

    def h(off):
        return num(le + off, 4)

    need(num(le + 8, 2) == 2 and num(le + 10, 2) == 4,
         'expected 386 Windows target')
    need(h(0x10) in (0x8020, 0x28000, 0x28020), 'not a static VxD')
    need(h(0x74) == 0, 'unexpected imported modules')
    page_size = h(0x28)
    page_count = h(0x14)
    need(page_size == 4096 and 0 < page_count <= 256,
         'unexpected page size/count for tiny probe')
    object_count = h(0x44)
    need(0 < object_count <= 32, 'unexpected object count')

    def obj(index):
        need(1 <= index <= object_count, 'bad object index')
        return struct.unpack('<6I', take(le + h(0x40) + 24 * (index - 1), 24))

    if system_vm or lifecycle or query or marker:
        # The C callee may live in a different CODE object. No executable
        # object in this tiny static probe may be discardable or pageable.
        for i in range(1, object_count + 1):
            size, _, flags, _, _, _ = obj(i)
            if size and flags & 4:
                need(flags & 0x2205 == 0x2205 and not flags & 0x10,
                     'nonresident executable object in service probe')
            if (lifecycle or query or marker) and size:
                need(flags & 0x2201 == 0x2201 and not flags & 0x10,
                     'nonresident lifecycle data object')

    def mapped(index, offset, length):
        size, _, flags, first, pages, _ = obj(index)
        need(0 <= offset <= size and length <= size - offset,
             'entry outside object')
        page, inside = divmod(offset, page_size)
        need(page < pages and inside + length <= page_size,
             'entry not in one mapped page')
        logical = first + page
        need(1 <= logical <= page_count, 'bad logical page index')
        entry = take(le + h(0x48) + 4 * (logical - 1), 4)
        physical = int.from_bytes(entry[:3], 'big')
        need(entry[3] == 0 and 1 <= physical <= page_count,
             'expected ordinary file-backed page')
        limit = h(0x2c) if physical == page_count and h(0x2c) else page_size
        need(inside + length <= limit, 'entry beyond initialized page bytes')
        pos = h(0x80) + (physical - 1) * page_size + inside
        return take(pos, length), flags, logical, inside

    # Ordinal one must be the only entry and it must be a 32-bit data pointer.
    entry = le + h(0x5c)
    need(take(entry, 2) == b'\x01\x03', 'expected exactly one 32-bit entry')
    index = num(entry + 2, 2)
    offset = num(entry + 5, 4)
    need(num(entry + 9, 1) == 0, 'unexpected extra exports')
    ddb, flags, page, inside = mapped(index, offset, 56)
    need(flags & 0x2203 == 0x2203 and not flags & 0x14,
         'DDB must be resident writable 32-bit data, not code')
    need(ddb[:24] == struct.pack('<IHHBBH8sI', 0, 0x030a, 0, 1, 0, 0,
                                 (b'PALMARK ' if marker else b'PALQUERY' if query else b'PALLIFE ' if lifecycle else b'PALSYSVM' if system_vm else b'PALPROBE'), 0x7fffffff), 'incorrect probe DDB')
    need(ddb[28:] == bytes(28), 'unexpected DDB API or service fields')
    if lifecycle or query:
        state_size = 28 if query else 16
        need(mapped(index, offset+56, state_size)[0] == bytes(state_size),
             'lifecycle state is not initially zero')

    # Verify the control slot has a genuine loader relocation. A zero in the
    # on-disk pointer is fine only when the loader can fix it up correctly.
    table = le + h(0x68)
    records = le + h(0x6c)
    start, end = num(table + 4 * (page - 1), 4), num(table + 4 * page, 4)
    need(start <= end and records + end <= le + h(0x70), 'bad fixup bounds')
    if marker:
        # The whole marker uses local branches and literal operands; the
        # DDB control pointer is the only permitted loader relocation.
        for logical in range(1, page_count + 1):
            if logical != page:
                need(num(table + 4 * (logical - 1), 4) ==
                     num(table + 4 * logical, 4),
                     'unexpected marker code/page relocation')
    pos = records + start
    found = []
    while pos < records + end:
        src, target = take(pos, 2)
        # Probe's data object contains only the one ordinary 32-bit fixup.
        need(src == 7 and target in (0, 0x10, 0x40, 0x50),
             'unexpected DDB fixup encoding')
        source = num(pos + 2, 2)
        pos += 4
        width = 2 if target & 0x40 else 1
        dest = num(pos, width)
        pos += width
        width = 4 if target & 0x10 else 2
        destoff = num(pos, width)
        pos += width
        need(source == inside + 24, 'unexpected DDB relocation location')
        code, cflags, _, _ = mapped(dest, destoff, 3)
        need(cflags & 0x2205 == 0x2205 and not cflags & 0x10,
             'control target is not resident 32-bit code')
        need(code == b'\x9c\x60\xfc', 'wrong control entry prologue')
        if system_vm:
            # Check the exact control-flow shape around the sole service site.
            # Permit either normal encoding of CMP EAX,1 and of ADD ESP,8.
            # The C call's rel32 may be relocated: this is not a full audit.
            prefix = mapped(dest, destoff + 3, 3)[0]
            if prefix == b'\x83\xf8\x01':
                cursor = 6
            else:
                need(mapped(dest, destoff + 3, 5)[0] == b'\x3d\x01\0\0\0',
                     'wrong system probe message gate')
                cursor = 8
            def control(n):
                nonlocal cursor
                value = mapped(dest, destoff + cursor, n)[0]
                cursor += n
                return value
            branch = control(2)
            need(branch[0] == 0x75, 'wrong system probe branch')
            success = cursor + branch[1]
            need(control(9) == b'\x53\xcd\x20\x03\x00\x01\x00\x53\xfc',
                 'wrong VMM system handle service or argument order')
            need(control(1) == b'\xe8', 'missing C check call')
            control(4)
            add = control(3)
            if add == b'\x81\xc4\x08':
                need(control(3) == b'\0\0\0', 'wrong C stack cleanup')
            else:
                need(add == b'\x83\xc4\x08', 'wrong C stack cleanup')
            # Both conditional branches must use the audited short encoding.
            need(control(4) == b'\x85\xc0\x75\x04', 'wrong C result branch')
            need(cursor == success, 'non-Device_Init branch enters service path')
            need(control(8) == b'\x61\x9d\xf8\xc3\x61\x9d\xf9\xc3',
                 'wrong control restoration/return')
        if lifecycle or query:
            audit_life_control(lambda off, length:
                               mapped(dest, destoff + off, length)[0],query)
        if marker:
            audit_marker_control(lambda off, length:
                                 mapped(dest, destoff + off, length)[0])
        found.append((dest, destoff))
    need(pos == records + end and len(found) == 1, 'missing/duplicate control fixup')

    # Some Watcom versions omit the Win3.x-specific header extension.
    # Only fill an omitted SDK word; never rewrite a different ABI or fixup.
    need(num(le + 0xc0, 2) == 0, 'unexpected LE device ID')
    version = num(le + 0xc2, 2)
    need(version == 0x030a or (stamp and version == 0), 'wrong LE DDK version')
    if version == 0:
        need(h(0x40) >= 0xc4, 'no space for LE VxD extension')
        struct.pack_into('<H', data, le + 0xc2, 0x030a)
    return bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--marker', action='store_true', help='audit intentional PALMARK startup stop')
    parser.add_argument('--query', action='store_true', help='audit PALQUERY')
    parser.add_argument('--lifecycle', action='store_true', help='audit PALLIFE')
    parser.add_argument('--system-vm', action='store_true', help='audit PALSYSVM instead of PALPROBE')
    parser.add_argument('--stamp', action='store_true', help='fill omitted DDK header word')
    parser.add_argument('file', type=Path)
    args = parser.parse_args()
    try:
        before = args.file.read_bytes()
        after = audit(before, args.stamp, args.system_vm, args.lifecycle, args.query, args.marker)
        audit(after, system_vm=args.system_vm, lifecycle=args.lifecycle, query=args.query, marker=args.marker)
        if before != after:
            args.file.write_bytes(after)
            print('Filled omitted LE SDK word with 030Ah')
    except (OSError, AuditError) as error:
        parser.exit(1, 'VxD audit failed: %s\n' % error)
    if args.marker:
        print("PASS: PALMARK resident LE and gated intentional DOS startup-stop marker")
    elif args.query:
        print("PASS: PALQUERY resident LE, gated single hook and callback return shape")
    elif args.lifecycle:
        print('PASS: PALLIFE resident LE, zero state and gated system/SHELL service bridge')
    elif args.system_vm:
        print('PASS: PALSYSVM static LE, resident DDB/control and gated VMM service site, no exported API/services')
    else:
        print('PASS: PALPROBE static LE, resident DDB and control fixup, no imports/API/services')


if __name__ == '__main__':
    main()
