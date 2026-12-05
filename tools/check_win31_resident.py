#!/usr/bin/env python3
"""Win16 NE audit: fixed/preloaded/non-discardable segments, writable data,
and optional code allocation reserve. Not a runtime residency proof."""
import argparse
import pathlib
import struct
import sys


def check(data, min_code_free=0):
    if not 0 <= min_code_free < 65536:
        raise ValueError('invalid minimum free code bytes')
    if data[:2] != b'MZ':
        raise ValueError('not MZ')
    ne = struct.unpack_from('<I', data, 0x3c)[0]
    if data[ne:ne+2] != b'NE':
        raise ValueError('not NE')
    count = struct.unpack_from('<H', data, ne+0x1c)[0]
    rel = struct.unpack_from('<H', data, ne+0x22)[0]
    start = ne + rel
    if not count or rel < 0x40 or start+8*count > len(data):
        raise ValueError('invalid segment table')
    for i in range(count):
        sector, length, flags, allocation = struct.unpack_from('<HHHH', data, start+8*i)
        if flags & 0x0010 or not flags & 0x0040 or flags & 0xf000:
            raise ValueError('segment %d not fixed/preload/non-discardable: %04x' % (i+1, flags))
        if flags & 1 and flags & 0x0080:
            raise ValueError('segment %d data read-only' % (i+1))
        if min_code_free and not flags & 1:
            # In an NE segment-table entry a zero length/allocation
            # represents 64 KiB, not zero bytes. Include allocation
            # as well as file-backed code. Sector zero has no file data.
            used = max((length or 65536) if sector else 0,
                       allocation or 65536)
            if 65536 - used < min_code_free:
                raise ValueError('code segment %d has %d free bytes; need %d' %
                                 (i+1, 65536 - used, min_code_free))
    return count


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('driver', type=pathlib.Path)
    p.add_argument('--min-code-free', type=int, default=0)
    a = p.parse_args()
    try:
        print('PASS: %d NE segments fixed, preload, non-discardable' %
              check(a.driver.read_bytes(), a.min_code_free))
        if a.min_code_free:
            print('PASS: every NE code segment reserves at least %d bytes' %
                  a.min_code_free)
    except (OSError, ValueError, struct.error) as exc:
        sys.exit('FAIL: Win16 residency/segment audit: ' + str(exc))
