#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Synthetic LE layout checks; no claim of a native link or boot."""
import importlib.util
import struct
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('probe', ROOT / 'tools/check_vxd_probe.py')
probe = importlib.util.module_from_spec(spec)
spec.loader.exec_module(probe)
LE = 0x80
PAGE = 4096
DDB = 0x400 + PAGE
FIX = LE + 0x120


def fixture(version=0x030a):
    b = bytearray(DDB + 56)
    b[:2] = b'MZ'
    struct.pack_into('<I', b, 0x3c, LE)
    b[LE:LE+2] = b'LE'
    struct.pack_into('<HH', b, LE+8, 2, 4)
    for off, value in {0x10: 0x8020, 0x14: 2, 0x28: PAGE, 0x2c: 56,
                       0x40: 0xc4, 0x44: 2, 0x48: 0xf4, 0x5c: 0xfc,
                       0x68: 0x110, 0x6c: 0x120, 0x70: 0x127,
                       0x80: 0x400}.items():
        struct.pack_into('<I', b, LE+off, value)
    struct.pack_into('<H', b, LE+0xc2, version)
    struct.pack_into('<6I', b, LE+0xc4, 16, 0, 0x2245, 1, 1, 0)
    struct.pack_into('<6I', b, LE+0xdc, 56, PAGE, 0x2243, 2, 1, 0)
    b[LE+0xf4:LE+0xfc] = b'\0\0\1\0\0\0\2\0'
    struct.pack_into('<BBHBI', b, LE+0xfc, 1, 3, 2, 1, 0)
    struct.pack_into('<3I', b, LE+0x110, 0, 0, 7)
    struct.pack_into('<BBHBH', b, FIX, 7, 0, 24, 1, 0)
    b[0x400:0x403] = b'\x9c\x60\xfc'
    struct.pack_into('<IHHBBH8sI', b, DDB, 0, 0x030a, 0, 1, 0, 0,
                     b'PALPROBE', 0x7fffffff)
    return b


def sys_fixture(version=0x030a):
    b = fixture(version)
    # Structural fixture only: arbitrary rel32 call placeholder.
    code = bytes.fromhex('9c 60 fc 83 f8 01 75 15 53 cd 20 03 00 01 00 '
                         '53 fc e8 00 00 00 00 83 c4 08 85 c0 75 04 '
                         '61 9d f8 c3 61 9d f9 c3')
    struct.pack_into('<I', b, LE+0xc4, len(code))
    b[0x400:0x400+len(code)] = code
    b[DDB+12:DDB+20] = b'PALSYSVM'
    return b


def life_fixture(version=0x030a):
    b = fixture(version) + bytes(16)
    # Host-assembled structural fixture: placeholder state and C fixups.
    code = bytes.fromhex(
        '9c60fc5383f801750fcd200300010089dab801000000eb0231d28b1c2452535068'
        '00000000fce80000000083c4105b83f801744d83f802754431c031d231f631ffe8'
        '3000000050414c4c4946452076303232383a2073797374656d20616e6420444f53'
        '20564d206c6966656379636c6520504153530059cd2004001700619df8c3619df9c3')
    struct.pack_into('<I', b, LE+0xc4, len(code))
    struct.pack_into('<I', b, LE+0xdc, 72)
    struct.pack_into('<I', b, LE+0x2c, 72)
    b[0x400:0x400+len(code)] = code
    b[DDB+12:DDB+20] = b'PALLIFE '
    return b


def query_fixture(version=0x030a):
    b = fixture(version) + bytes(28)
    # Independently GNU-assembled wrapper, with placeholder C fixups.
    code = bytes.fromhex(
        '9c60fc5383f801750fcd200300010089dab801000000eb0231d28b1c24525350'
        '6800000000fce80000000083c4105b83f801741f83f8027516b82f000000e800'
        '0000005e83c614cd20410001007204619df8c3619df9c39c60fc555368000000'
        '00e80000000083c40c85c07404619df8c3619df9c3'
    )
    struct.pack_into('<I', b, LE+0xc4, len(code))
    struct.pack_into('<I', b, LE+0xdc, 84)
    struct.pack_into('<I', b, LE+0x2c, 84)
    b[0x400:0x400+len(code)] = code
    b[DDB+12:DDB+20] = b'PALQUERY'
    return b


def marker_fixture(version=0x030a):
    b = fixture(version)
    # Independently GNU-assembled marker with literal/local operands only.
    code = bytes.fromhex(
        '9c60fc83f8017404619df8c353cd20030001003b1c245a752b85db7427e81f00'
        '000050414c4d41524b2076303233303a2073797374656d20564d206d61746368'
        '005eeb28e82200000050414c4d41524b2076303233303a2073797374656d2056'
        '4d206d69736d61746368005e31c0cd20be000100619df9c3'
    )
    struct.pack_into('<I', b, LE+0xc4, len(code))
    b[0x400:0x400+len(code)] = code
    b[DDB+12:DDB+20] = b'PALMARK '
    return b


class AuditTest(unittest.TestCase):
    def test_valid(self):
        b = fixture()
        self.assertEqual(probe.audit(b), bytes(b))

    def test_stamp_only_sdk_word(self):
        b = fixture(0)
        with self.assertRaises(probe.AuditError):
            probe.audit(b)
        self.assertEqual(probe.audit(b, True), bytes(fixture()))
        self.assertEqual(b[LE+0xc2:LE+0xc4], b'\0\0')

    def test_reject_malformed(self):
        mutations = [(LE, 0x4e), (LE+0x12, 3), (LE+0x74, 1),
                     (LE+0xf4+6, 0), (LE+0xfc, 2), (LE+0xdc+8, 0x45),
                     (LE+0xdc+9, 0x20), (DDB+6, 1), (DDB+28, 1),
                     (DDB+52, 1), (FIX+2, 23), (FIX+4, 2), (FIX, 5),
                     (LE+0x118, 0), (0x400, 0xcc), (LE+0xc2, 0xb)]
        for off, value in mutations:
            with self.subTest(off=hex(off), value=value):
                b = fixture()
                b[off] = value
                with self.assertRaises(probe.AuditError):
                    probe.audit(b, True)

    def test_build_guard(self):
        # Fake tools exercise only shell orchestration; fixture is NOT a VxD.
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            (root / 'bin').mkdir()
            (root / 'tools').mkdir()
            (root / 'tools/check_vxd_probe.py').write_bytes(
                (ROOT / 'tools/check_vxd_probe.py').read_bytes())
            (root / 'fixture.bin').write_bytes(fixture(0))
            for name, body in [('wasm', 'exit 0'), ('wcc386', 'exit 0'),
                               ('wlink', 'cp fixture.bin build/vxd/PALPROBE.386')]:
                path = root / 'bin' / name
                path.write_text('#!/bin/sh\n' + body + '\n')
                path.chmod(0o755)
            env = dict(os.environ, PATH=str(root / 'bin') + ':' + os.environ['PATH'])
            cmd = ['sh', str(ROOT / 'windows/win31/vxd/build-probe.sh')]
            def run():
                return subprocess.run(cmd, cwd=root, env=env, capture_output=True)
            out = root / 'build/vxd/PALPROBE.386'
            result = run()
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(out.read_bytes(), bytes(fixture()))
            (root / 'fixture.bin').write_bytes(b'MZ')
            self.assertNotEqual(run().returncode, 0)
            self.assertFalse(out.exists())
            (root / 'fixture.bin').write_bytes(fixture())
            self.assertEqual(run().returncode, 0)
            (root / 'bin/wlink').write_text('#!/bin/sh\nexit 1\n')
            self.assertNotEqual(run().returncode, 0)
            self.assertFalse(out.exists())

    def test_system_probe_shape(self):
        b = sys_fixture()
        self.assertEqual(probe.audit(b, system_vm=True), bytes(b))
        self.assertEqual(probe.audit(sys_fixture(0), True, True), bytes(b))
        with self.assertRaises(probe.AuditError):
            probe.audit(b)
        with self.assertRaises(probe.AuditError):
            probe.audit(fixture(), system_vm=True)
        # Every byte of wrapper except the rel32 placeholder is audited.
        for off in list(range(18)) + list(range(22, 37)):
            with self.subTest(off=off):
                bad = bytearray(b)
                bad[0x400+off] ^= 1
                with self.assertRaises(probe.AuditError):
                    probe.audit(bad, system_vm=True)
        # Alternate immediate encodings emitted by some assemblers.
        code = bytes.fromhex('9c 60 fc 3d 01 00 00 00 75 18 53 cd 20 03 00 01 00 '
                             '53 fc e8 00 00 00 00 81 c4 08 00 00 00 85 c0 75 04 '
                             '61 9d f8 c3 61 9d f9 c3')
        struct.pack_into('<I', b, LE+0xc4, len(code))
        b[0x400:0x400+len(code)] = code
        self.assertEqual(probe.audit(b, system_vm=True), bytes(b))

    def test_system_build_guard(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            (root / 'bin').mkdir()
            (root / 'tools').mkdir()
            (root / 'tools/check_vxd_probe.py').write_bytes(
                (ROOT / 'tools/check_vxd_probe.py').read_bytes())
            (root / 'fixture.bin').write_bytes(sys_fixture(0))
            for name, body in [('wasm', 'exit 0'), ('wcc386', 'exit 0'),
                               ('wlink', 'cp fixture.bin build/vxd/PALSYSVM.386')]:
                path = root / 'bin' / name
                path.write_text('#!/bin/sh\n' + body + '\n')
                path.chmod(0o755)
            env = dict(os.environ, PATH=str(root / 'bin') + ':' + os.environ['PATH'])
            cmd = ['sh', str(ROOT / 'windows/win31/vxd/build-sysprobe.sh')]
            def run():
                return subprocess.run(cmd, cwd=root, env=env, capture_output=True)
            out = root / 'build/vxd/PALSYSVM.386'
            result = run()
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(out.read_bytes(), bytes(sys_fixture()))
            # A stale loader-only file is not a valid service probe.
            (root / 'fixture.bin').write_bytes(fixture())
            self.assertNotEqual(run().returncode, 0)
            self.assertFalse(out.exists())
            (root / 'fixture.bin').write_bytes(sys_fixture())
            self.assertEqual(run().returncode, 0)
            (root / 'bin/wlink').write_text('#!/bin/sh\nexit 1\n')
            self.assertNotEqual(run().returncode, 0)
            self.assertFalse(out.exists())

    def test_lifecycle_probe_shape(self):
        b = life_fixture()
        self.assertEqual(probe.audit(b, lifecycle=True), bytes(b))
        self.assertEqual(probe.audit(life_fixture(0), True, lifecycle=True), bytes(b))
        with self.assertRaises(probe.AuditError):
            probe.audit(b, system_vm=True)
        with self.assertRaises(probe.AuditError):
            probe.audit(sys_fixture(), lifecycle=True)
        # Perturb every byte of the wrapper except two relocatable operands.
        size = struct.unpack_from('<I', b, LE+0xc4)[0]
        skipped = set(range(33,37)) | set(range(39,43))
        for off in range(size):
            if off in skipped:
                continue
            with self.subTest(off=off):
                bad = bytearray(b)
                bad[0x400+off] ^= 1
                with self.assertRaises(probe.AuditError):
                    probe.audit(bad, lifecycle=True)
        bad = bytearray(b)
        bad[DDB+56] = 1
        with self.assertRaises(probe.AuditError):
            probe.audit(bad, lifecycle=True)

    def test_lifecycle_build_guard(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            (root / 'bin').mkdir()
            (root / 'tools').mkdir()
            (root / 'tools/check_vxd_probe.py').write_bytes(
                (ROOT / 'tools/check_vxd_probe.py').read_bytes())
            (root / 'fixture.bin').write_bytes(life_fixture(0))
            for name, body in [('wasm', 'exit 0'), ('wcc386', 'exit 0'),
                               ('wlink', 'cp fixture.bin build/vxd/PALLIFE.386')]:
                path = root / 'bin' / name
                path.write_text('#!/bin/sh\n' + body + '\n')
                path.chmod(0o755)
            env = dict(os.environ, PATH=str(root / 'bin') + ':' + os.environ['PATH'])
            cmd = ['sh', str(ROOT / 'windows/win31/vxd/build-lifeprobe.sh')]
            def run():
                return subprocess.run(cmd, cwd=root, env=env, capture_output=True)
            out = root / 'build/vxd/PALLIFE.386'
            result = run()
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(out.read_bytes(), bytes(life_fixture()))
            (root / 'fixture.bin').write_bytes(sys_fixture())
            self.assertNotEqual(run().returncode, 0)
            self.assertFalse(out.exists())
            (root / 'fixture.bin').write_bytes(life_fixture())
            self.assertEqual(run().returncode, 0)
            (root / 'bin/wlink').write_text('#!/bin/sh\nexit 1\n')
            self.assertNotEqual(run().returncode, 0)
            self.assertFalse(out.exists())

    def test_query_probe_shape(self):
        b = query_fixture()
        self.assertEqual(probe.audit(b, query=True), bytes(b))
        self.assertEqual(probe.audit(query_fixture(0), True, query=True), bytes(b))
        with self.assertRaises(probe.AuditError):
            probe.audit(b, lifecycle=True)
        with self.assertRaises(probe.AuditError):
            probe.audit(life_fixture(), query=True)
        size = struct.unpack_from('<I', b, LE+0xc4)[0]
        code = b[0x400:0x400+size]
        # Only state and external C call operands are opaque to this audit.
        skipped = set()
        for prefix in (b'\x68', b'\xe8'):
            for off in range(size-4):
                if code[off:off+5] == prefix+bytes(4):
                    if prefix == b'\xe8' and code[off+5] == 0x5e:
                        continue  # callback-relative call must be audited
                    skipped.update(range(off+1, off+5))
        for off in range(size):
            if off in skipped:
                continue
            with self.subTest(off=off):
                bad = bytearray(b)
                bad[0x400+off] ^= 1
                with self.assertRaises(probe.AuditError):
                    probe.audit(bad, query=True)
        bad = bytearray(b)
        bad[DDB+83] = 1
        with self.assertRaises(probe.AuditError):
            probe.audit(bad, query=True)

    def test_query_build_guard(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            (root / 'bin').mkdir()
            (root / 'tools').mkdir()
            (root / 'tools/check_vxd_probe.py').write_bytes(
                (ROOT / 'tools/check_vxd_probe.py').read_bytes())
            (root / 'fixture.bin').write_bytes(query_fixture(0))
            for name, body in [('wasm', 'exit 0'), ('wcc386', 'exit 0'),
                               ('wlink', 'cp fixture.bin build/vxd/PALQUERY.386')]:
                path = root / 'bin' / name
                path.write_text('#!/bin/sh\n' + body + '\n')
                path.chmod(0o755)
            env = dict(os.environ, PATH=str(root / 'bin') + ':' + os.environ['PATH'])
            cmd = ['sh', str(ROOT / 'windows/win31/vxd/build-queryprobe.sh')]
            def run():
                return subprocess.run(cmd, cwd=root, env=env, capture_output=True)
            out = root / 'build/vxd/PALQUERY.386'
            result = run()
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(out.read_bytes(), bytes(query_fixture()))
            (root / 'fixture.bin').write_bytes(sys_fixture())
            self.assertNotEqual(run().returncode, 0)
            self.assertFalse(out.exists())
            (root / 'fixture.bin').write_bytes(query_fixture())
            self.assertEqual(run().returncode, 0)
            (root / 'bin/wlink').write_text('#!/bin/sh\nexit 1\n')
            self.assertNotEqual(run().returncode, 0)
            self.assertFalse(out.exists())

    def test_marker_probe_shape(self):
        b = marker_fixture()
        self.assertEqual(probe.audit(b, marker=True), bytes(b))
        self.assertEqual(probe.audit(marker_fixture(0), True, marker=True), bytes(b))
        with self.assertRaises(probe.AuditError):
            probe.audit(b, query=True)
        with self.assertRaises(probe.AuditError):
            probe.audit(query_fixture(), marker=True)
        size = struct.unpack_from('<I', b, LE+0xc4)[0]
        # Unlike earlier probes, every instruction/data byte is audited.
        for off in range(size):
            with self.subTest(off=off):
                bad = bytearray(b)
                bad[0x400+off] ^= 1
                with self.assertRaises(probe.AuditError):
                    probe.audit(bad, marker=True)

        # Insert an extra plausible code-page fixup before the DDB one.
        # The page-table end and fixup record extent must move with it.
        extra = bytearray(b)
        old = bytes(extra[FIX:FIX+7])
        extra[FIX:FIX+14] = struct.pack('<BBHBH', 7, 0, 4, 2, 0) + old
        struct.pack_into('<3I', extra, LE+0x110, 0, 7, 14)
        struct.pack_into('<I', extra, LE+0x70, 0x12e)
        with self.assertRaisesRegex(probe.AuditError, 'marker code/page relocation'):
            probe.audit(extra, marker=True)

    def test_marker_build_guard(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            (root / 'bin').mkdir()
            (root / 'tools').mkdir()
            (root / 'tools/check_vxd_probe.py').write_bytes(
                (ROOT / 'tools/check_vxd_probe.py').read_bytes())
            (root / 'fixture.bin').write_bytes(marker_fixture(0))
            for name, body in [('wasm', 'exit 0'), ('wcc386', 'exit 0'),
                               ('wlink', 'cp fixture.bin build/vxd/PALMARK.386')]:
                path = root / 'bin' / name
                path.write_text('#!/bin/sh\n' + body + '\n')
                path.chmod(0o755)
            env = dict(os.environ, PATH=str(root / 'bin') + ':' + os.environ['PATH'])
            cmd = ['sh', str(ROOT / 'windows/win31/vxd/build-markprobe.sh')]
            def run():
                return subprocess.run(cmd, cwd=root, env=env, capture_output=True)
            out = root / 'build/vxd/PALMARK.386'
            result = run()
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(out.read_bytes(), bytes(marker_fixture()))
            (root / 'fixture.bin').write_bytes(sys_fixture())
            self.assertNotEqual(run().returncode, 0)
            self.assertFalse(out.exists())
            (root / 'fixture.bin').write_bytes(marker_fixture())
            self.assertEqual(run().returncode, 0)
            (root / 'bin/wlink').write_text('#!/bin/sh\nexit 1\n')
            self.assertNotEqual(run().returncode, 0)
            self.assertFalse(out.exists())

    def test_truncated(self):
        for length in (0, 2, 64, LE+0xc3, DDB+55):
            with self.subTest(length=length):
                with self.assertRaises(probe.AuditError):
                    probe.audit(fixture()[:length])


if __name__ == '__main__':
    unittest.main(verbosity=2)
