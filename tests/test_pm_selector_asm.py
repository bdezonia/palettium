#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Strict GAS translation auditing the native 16-bit descriptor observer."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[1]
EXPECTED="5589e5669c666006c47e088b5e0631c96631c0660f02c3750583c901eb036631c026668945046631c0660f03c3750583c902eb036631c026668945080f00e3750383c9040f00eb750383c90826890d8cc883e00326894502076661669d5dcb"

def main():
    out=[".intel_syntax noprefix",".code16",".text"]
    for raw in (ROOT/"windows/win31/palps16.asm").read_text().splitlines():
        line=raw.split(";",1)[0].strip()
        if not line or line in (".386",
            "PALPS_CODE segment word public use16 'CODE'","assume cs:PALPS_CODE",
            "PALPS_CODE ends","end","_pal_pm_observe16 endp"):
            continue
        if line=="public _pal_pm_observe16":
            out.append(".globl _pal_pm_observe16")
        elif line=="_pal_pm_observe16 proc far":
            out.append("_pal_pm_observe16:")
        elif line in ("no_lar:","got_lar:","no_lsl:","got_lsl:","no_read:","no_write:"):
            out.append(line)
        else:
            assert re.fullmatch(r"(push|pop|pushfd|popfd|pushad|popad|mov|les|xor|or|lar|lsl|verr|verw|jnz|jmp|and|retf)( .+)?",line),line
            out.append(line.replace(" short "," "))
    if not all(shutil.which(t) for t in ("as","objcopy","readelf")):
        print("SKIP: GNU binutils unavailable; PM selector source structure only")
        return
    with tempfile.TemporaryDirectory(prefix="pal-selector-") as d:
        src=Path(d)/"observe.s"
        obj=src.with_suffix(".o")
        raw=src.with_suffix(".bin")
        src.write_text("\n".join(out)+"\n")
        subprocess.run(["as","--32","-o",str(obj),str(src)],check=True)
        subprocess.run(["objcopy","-O","binary","-j",".text",str(obj),str(raw)],check=True)
        actual=raw.read_bytes().hex()
        assert actual==EXPECTED,(actual,EXPECTED)
        assert "There are no relocations" in subprocess.check_output(["readelf","-rW",str(obj)],text=True)
    print("PASS: native selector observer exact LAR/LSL/VERR/VERW, actual CS privilege, local writes, no candidate load or memory reference")
if __name__=="__main__":
    main()
