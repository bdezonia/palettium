#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Assemble a strict, syntax-only GAS translation of the MASM source.
Checks instruction bytes, service ordinals and branch destinations.
Not a Watcom OMF, LE or running-VMM test.
"""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "windows/win31/vxd/palvap.asm"
PRO = "9c60fc"
END = "8944241c619dc3"
CODE = {
    "os_high_linear": "8b4424048b4004c3",
    "os_build_aperture": PRO+"8b5c24286a006a006a1268ffff000053cd207a00010083c4148b7c242c8907895704619dc3",
    "os_alloc_aperture": PRO+"8b5c24288b74242c6a006a01ff36ff760453cd207800010083c414"+END,
    "os_get_aperture": PRO+"8b5c24288b74242c6a005356cd207b00010083c40c8b7c24308907895704619dc3",
    "os_set_aperture": PRO+"8b5c24288b74242c8b7c24306a00ff37ff77045356cd207c00010083c414"+END,
    "os_map_a000": PRO+"8b5c24286a006a1068a00000005368a0000000cd205e00010083c414"+END,
}

def translate():
    out = [".intel_syntax noprefix", ".code32", ".text"]
    entries, externs, publics = [], [], []
    for raw in SOURCE.read_text().splitlines():
        line = raw.split(";", 1)[0].strip()
        if not line or line in (".386p", ".model flat", "_LTEXT segment dword public use32 'CODE'",
                                 "assume cs:_LTEXT", "_LTEXT ends", "end"):
            continue
        if m := re.fullmatch(r"extrn (\w+):near", line):
            externs.append(m[1])
            out.append(".extern "+m[1])
        elif m := re.fullmatch(r"public (\w+)", line):
            publics.append(m[1])
            out.append(".globl "+m[1])
        elif m := re.fullmatch(r"(\w+) proc near", line):
            entries.append(m[1])
            out.append(m[1]+":")
        elif re.fullmatch(r"\w+ endp", line):
            assert line.split()[0]==entries[-1]
        else:
            assert re.fullmatch(r"(pushfd|pushad|cld|int|dd|movzx|mov|popad|popfd|ret|push|add|setc|xor|test|cmp|shr|jz|jnz|jb|ja|jmp)( .+)?", line), line
            line = re.sub(r"\b([0-9][0-9a-fA-F]*)h\b", r"0x\1", line)
            line = re.sub(r"^dd ", ".long ", line)
            out.append(line.replace(" short ", " "))
    assert entries==publics==["_pal_vdd_"+name for name in CODE]
    assert not externs
    return "\n".join(out)+"\n"

def main():
    asm=translate()
    if not all(shutil.which(command) for command in ("as","objcopy","readelf")):
        print("SKIP: GNU binutils unavailable; native aperture ASM structure checked only")
        return
    with tempfile.TemporaryDirectory(prefix="pal-vdd-asm-") as tmp:
        src=Path(tmp)/"bridge.s"
        obj=src.with_suffix(".o")
        raw=src.with_suffix(".bin")
        src.write_text(asm)
        subprocess.run(["as","--32","-o",str(obj),str(src)],check=True)
        subprocess.run(["objcopy","-O","binary","-j",".text",str(obj),str(raw)],check=True)
        actual=raw.read_bytes()
        expected=bytes.fromhex("".join(CODE.values()))
        assert actual==expected,(actual.hex(),expected.hex())
        rel=subprocess.check_output(["readelf","-rW",str(obj)],text=True)
        assert "There are no relocations" in rel,rel
    print("PASS: six private LDT/physical aperture shims: exact service bytes, arguments, saved registers and no relocations")

if __name__=="__main__":
    main()
