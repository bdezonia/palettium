#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Assemble a strict, syntax-only GAS translation of the MASM source.
Checks instruction bytes, service ordinals, fixed callback relocations.
Not a Watcom OMF, LE or running-VMM test.
"""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "windows/win31/vxd/palvressvc.asm"
PRO = "9c60fc"
END = "8944241c619dc3"
CODE = {
    "version": PRO+"cd20000001000fb7c0"+END,
    "system": PRO+"cd2003000100895c241c619dc3",
    "query": PRO+"8b4424288b4c242c6a005150cd207400010083c40c"+END,
    "assign": PRO+"6a006a006a2068a0000000cd207200010083c410"+END,
    "hook_page": PRO+"8b442428be00000000cd20710001000f93c00fb6c0"+END,
    "install_port": PRO+"8b542428be00000000cd20960001000f93c00fb6c0"+END,
    "enable_global": PRO+"8b542428cd2097000100619dc3",
}
SYMBOLS = {"PAL_VDD_PAGE_FAULT", "PAL_VDD_IO_TRAP"}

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
            assert re.fullmatch(r"(pushfd|pushad|cld|int|dd|movzx|mov|popad|popfd|ret|push|add|setnc)( .+)?", line), line
            line = re.sub(r"\b([0-9][0-9a-fA-F]*)h\b", r"0x\1", line)
            line = re.sub(r"^dd ", ".long ", line)
            out.append(line)
    assert entries==publics==["_pal_vdd_os_"+name for name in CODE]
    assert set(externs)==SYMBOLS and len(externs)==2
    return "\n".join(out)+"\n"

def main():
    asm=translate()
    if not all(shutil.which(command) for command in ("as","objcopy","readelf")):
        print("SKIP: GNU binutils unavailable; native resource ASM structure checked only")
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
        rows=re.findall(r"^([0-9a-f]+)\s+[0-9a-f]+\s+(R_386_\w+)\s+[0-9a-f]+\s+(\w+)",rel,re.M)
        prev=sum(len(bytes.fromhex(CODE[k])) for k in ("version","system","query","assign"))
        page=prev+len(bytes.fromhex(PRO))+4+1
        port=page+len(bytes.fromhex(CODE["hook_page"]))
        assert [(int(a,16),b,c) for a,b,c in rows]==[
            (page,"R_386_32","PAL_VDD_PAGE_FAULT"),(port,"R_386_32","PAL_VDD_IO_TRAP")],rel
    print("PASS: seven VMM assembly shims: exact instructions, argument layout, saved registers and two fixed handler relocations")

if __name__=="__main__":
    main()
