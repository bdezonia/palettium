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
SOURCE = ROOT / "windows/win31/vxd/palvbus.asm"
PRO = "9c60fc"
END = "8944241c619dc3"
CODE = {
    "os_map_resident_a000": "9c60fc6a0068000001006800000a00cd206c00010083c40c8944241c619dc3",
    "os_map_resident_b800": "9c60fc6a0068008000006800800b00cd206c00010083c40c8944241c619dc3",
    "os_in8": "9c528b54240c31c0ec5a9dc3",
    "os_out8": "50528b54240c8b442410ee5a58c3",
    "os_out16": "50528b54240c8b44241066ef5a58c3",
    "os_read8s": "9c608b7424288b7c242c8b4c2430061e07fcf3a407619dc3",
    "os_write8s": "9c608b7c24288b74242c8b4c2430061e07fcf3a407619dc3",
    "os_map_owner_page": "9c60fc8b5c24288b54242c31c085db742081faa0000000721881fabf00000077106a006a01525352cd205e00010083c4148944241c619dc3",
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
        elif line == "map_done:":
            out.append(line)
        else:
            assert re.fullmatch(r"(pushfd|pushad|cld|int|dd|movzx|mov|popad|popfd|ret|push|pop|add|setc|xor|test|cmp|shr|jz|jnz|jb|ja|jmp|in|out|rep)( .+)?", line), line
            line = re.sub(r"\b([0-9][0-9a-fA-F]*)h\b", r"0x\1", line)
            line = re.sub(r"^dd ", ".long ", line)
            out.append(line.replace(" short ", " "))
    assert entries==publics==["_pal_vdd_"+name for name in CODE]
    assert not externs
    return "\n".join(out)+"\n"

def main():
    asm=translate()
    if not all(shutil.which(command) for command in ("as","objcopy","readelf")):
        print("SKIP: GNU binutils unavailable; native owner bus ASM structure checked only")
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
    print("PASS: eight resident bus/owner page shims: exact service bytes, arguments, saved registers and no relocations")

if __name__=="__main__":
    main()
