# SPDX-License-Identifier: Apache-2.0
"""Tiny 16-bit code fixtures for the viewer's post-link checker."""
from pathlib import Path
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from win31_grab_abi import inspect

with tempfile.TemporaryDirectory() as directory:
    path = Path(directory)/'code'
    def verify(data, entry, expected, partial=False):
        path.write_bytes(bytes.fromhex(data))
        result, _ = inspect(path, entry)
        assert result.split()[0] == 'pop='+expected, result
        assert (' partial' in result) == partial, result

    # Both entries return through a shared epilogue before the second one.
    verify('90 ca 0a 00 90 eb fa', 4, '10')
    verify('ca 04 00 e9 fa ff', 3, '4')
    # One branch has a different cleanup. The result must remain unresolved.
    verify('ca 04 00 74 fb ca 0a 00', 3, '4,10', True)
    # An indirect jump or invalid target cannot borrow a nearby far return.
    verify('ff e0 ca 0a 00', 0, '-', True)
    verify('eb 30 ca 0a 00', 0, '-', True)
    verify('b8 ca 0a cb', 0, '0')
    print('PASS: shared Win16 returns, mixed cleanup and unresolved jumps')
