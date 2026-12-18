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
SOURCE = ROOT / "windows/win31/vxd/palvfence.asm"
PRO = "9c60fc"
END = "8944241c619dc3"
CODE = {
    "sched_current": PRO+"cd2001000100895c241c619dc3",
    "sched_reentry": PRO+"cd2006000100894c241c619dc3",
    "sched_next": PRO+"8b5c2428cd203b000100895c241c619dc3",
    "sched_critical": PRO+"cd20f10001000f92c00fb6c08b7c2428891f894f04894708619dc3",
    "os_close_v86": PRO+"8b5c24286a006a076a006af86a2068a000000053cd206000010083c41c"+END,
    "os_v86_ptes": PRO+"8b5c24288b4c242c31c085db74188b4304a9ff0f000075273d0000100072203d0000f4ff7719c1e80c05a00000006a00516a2050cd206100010083c410eb0231c0"+END,
    "os_trap_local": PRO+"8b5c24288b54242ccd2098000100619dc3",
    "os_client_pte": PRO+"8b442428c1e80c8b4c242c6a00516a0150cd206100010083c410"+END,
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
        elif re.fullmatch(r"fence_pte_\w+:",line):
            out.append(line)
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
        print("SKIP: GNU binutils unavailable; native fence ASM structure checked only")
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
    print("PASS: eight VMM fence shims: exact service bytes, arguments, branches, saved registers and no relocations")

if __name__=="__main__":
    main()
