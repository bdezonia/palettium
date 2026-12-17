#!/usr/bin/env python3
"""Apply the v0258 deletions after extracting the incremental overlay.

Only delete exact v0257 files (or previously absent files). Validate every
candidate before removing any; local edits must be reviewed manually.
Run from any directory; the repository root is relative to this script.
"""
import hashlib
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
EXPECTED = {
    'makefiles/Makefile.pmselector': '3454832e705aa11c648e7de9969eacea2994f7eeb4be1d6d7d215d7a4e4f5d04',
    'tests/test_pm_native_guard.c': '133d75861af322f113cc935ed47ad651d7a08bd5a51acc3a6aa53bbb1271443e',
    'tests/test_pm_selector.c': 'b084b2e0390da4f86bf481f1d322fbd1f3925883bef459885303b2b57ebd9628',
    'tests/test_pm_selector_asm.py': 'a3a6650e03f36666b4a0dde8b9138bcce49fb76a1b3c6031eede32564928f324',
    'tests/test_vdd_aperture_asm.py': 'f8e362b82095734027a767025b0889639f916d4d4aa7f70780277d2c50b8c98c',
    'tests/test_vdd_pm_asm.py': 'f7750f0f81c6273f6ac9e31df8d38858eafef8e991ba62447e8adc53b89766b3',
    'windows/win31/build-pmselector.sh': 'acd7f1a682bffd2d4adf8ce63db9728a3780b1e191f7bbecb31d015644e0129f',
    'windows/win31/pal_pm_client.c': '80ff986bbf96283241ea82a9a6a1cb22d0cba2004c795784a023a0407c5c6703',
    'windows/win31/pal_pm_client.h': 'ce9a69efdddca21adca21a015401c4fe80fc9238c260ecb23416284a0dcbf715',
    'windows/win31/pal_pm_native.c': '50ffb03fe93fa80e374073cef708f8a3a0e77b2e0f93f5f316dd49cf09c97f8e',
    'windows/win31/pal_pm_native.h': '9f3c92e03c088ff61d1db8121b76595face553e4548664461f1d266e0015ae24',
    'windows/win31/pal_pm_protocol.h': 'c69f4769bafdaa58dee1b2714848303fb57c43c7dd1fe80108c254540313249d',
    'windows/win31/pal_pm_selector.c': '9b9ac9d324bbda53e8c23f9aed8b59a77e0be49a3bac1a2a57a56eb4dfdc56fc',
    'windows/win31/pal_pm_selector.h': '6fd090fc698e0a0158195b8afb4a1a9207fe130b7dd9780e537147af4c04f75e',
    'windows/win31/palpm16.asm': 'f7ec4515271ed50a41263b454ddaadd763c510c951c00e069fc6b15d55421691',
    'windows/win31/palps16.asm': '4e2d60a775f0b4e4ea7bc1b9f8734bb8fd9f2d36735390abd48683c4c979d3b6',
    'windows/win31/palpsel.c': 'f54812f84ba93422bcdccbe7cc66b47d9b5b0228f6f629e19a4ba508a7eee6a3',
    'windows/win31/vxd/pal_vdd_aperture.c': '99edc8faa85d632d9c30060d6303ad585ea29aefd32859724fbc3cbd2085ecc1',
    'windows/win31/vxd/pal_vdd_aperture.h': 'b944ac25fe8e3300c90517f183a0e19860e7d58cbe61bde07a8ae2dabbcc83b5',
    'windows/win31/vxd/pal_vdd_interval.c': 'a5bd6957fabe5e290ebeb2b714b0c587129227f9de47fc06b82c691c1dfaa280',
    'windows/win31/vxd/pal_vdd_interval.h': '847de6649bd76b1b8bd0aad8cd9583e30f7ae959c5412e3821cfb5b71ba1545e',
    'windows/win31/vxd/pal_vdd_pm.c': 'a042d294d10c184f05c67fd18c2b01d87b607655f51c9366fa11de7e1283651a',
    'windows/win31/vxd/pal_vdd_pm.h': 'ef6a36147b096d6ee883d3a900d0357719cb2a6976bb2ef1bb1b358355f81261',
    'windows/win31/vxd/palvap.asm': '15c6e6693dbe141d9312b7dba28f055f6ab2ea5ae1cfdfa87874314726a1d97e',
    'windows/win31/vxd/palvpm.asm': 'a7e8794c2ae4a938b6eb04c59e1b4801686cea63d6d9a2e5c14f17a08f8f02ec',
}
def main():
    pending = []
    errors = []
    for name, digest in EXPECTED.items():
        path = ROOT/name
        if path.is_symlink() or path.resolve() != path:
            errors.append(name + ": symlink or redirected path")
        elif path.exists():
            if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != digest:
                errors.append(name + ": differs from v0257; review manually")
            else:
                pending.append(path)
    if errors:
        print("\n".join(errors), file=sys.stderr)
        return 1
    for path in pending:
        path.unlink()
        print("Removed", path.relative_to(ROOT))
    print("v0258 prune complete: {} removed, {} already absent".format(
        len(pending), len(EXPECTED)-len(pending)))
    return 0

if __name__ == "__main__":
    sys.exit(main())
