#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Strict syntax translation and byte/relocation audit of both PM bridges.
Not Watcom OMF, NE/LE linking, or proof of live Win386 API behavior.
"""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[1]
NATIVE=ROOT/"windows/win31/vxd/palvpm.asm"
WIN16=ROOT/"windows/win31/palpm16.asm"
# 32-bit: saved flags/registers, EBP/EBX cdecl args, near C call
# (relocation), exact CF split to future public dispatcher.
CODE32="9c60fc5553e8fcffffff83c40885c0740983f8017508619df8c3619df9c3619dfc31c031f6cd20be000100ebf8"
# 16-bit: BP frame, full saved context, SS:BP far arguments,
# independent local ES buffer, indirect FAR call, saved result DI,
# result stores, balanced segment/register/flag restore, far return.
CODE16=("5589e5669c66601e060fa00fa8fc06c47e0a"
        "26660fb70526660fb75d0226660fb74d0426660fb7550626660fb7750826660fb77d0a"
        "0755ff5e065d57c47e0a26890526895d0226894d042689550626897508582689450a"
        "0fa90fa1071f6661669d5dcb")

def translated(path,bits):
    output=[".intel_syntax noprefix",f".code{bits}",".text"]
    proc=public=ext=None
    for raw in path.read_text().splitlines():
        line=raw.split(";",1)[0].strip()
        if not line or line in (".386",".386p",".model flat",
            "_LTEXT segment dword public use32 'CODE'","assume cs:_LTEXT","_LTEXT ends",
            "PALPM_CODE segment word public use16 'CODE'","assume cs:PALPM_CODE",
            "PALPM_CODE ends","end"):
            continue
        if m:=re.fullmatch(r"extrn (\w+):near",line):
            assert not ext
            ext=m[1]
            output.append(".extern "+ext)
        elif m:=re.fullmatch(r"public (\w+)",line):
            assert not public
            public=m[1]
            output.append(".globl "+public)
        elif m:=re.fullmatch(r"(\w+) proc (near|far)",line):
            assert not proc and (m[2]=="near")== (bits==32)
            proc=m[1]
            output.append(proc+":")
        elif m:=re.fullmatch(r"(\w+) endp",line):
            assert proc==m[1]
        elif line in ("pm_chain:","pm_fatal:","pm_stop:"):
            assert bits==32
            output.append(line)
        elif line=="call dword ptr [bp+6]":
            assert bits==16
            # MASM USE16 dword memory operand denotes 16:16 FAR.
            output.append("lcall [bp+6]")
        else:
            assert re.fullmatch(r"(push|pop|pushfd|popfd|pushad|popad|cld|clc|stc|call|add|test|cmp|jz|jne|xor|int|dd|jmp|ret|retf|mov|movzx|les)( .+)?",line),line
            line=re.sub(r"\b([0-9][0-9a-fA-F]*)h\b",r"0x\1",line)
            line=re.sub(r"^dd ",".long ",line)
            output.append(line.replace(" short "," "))
    assert public==proc==("PAL_VDD_PM_PRIVATE" if bits==32 else "_pal_pm_call16")
    assert ext==("_pal_vdd_pm_reply_native" if bits==32 else None)
    return "\n".join(output)+"\n"

def main():
    sources=[(NATIVE,32,CODE32),(WIN16,16,CODE16)]
    translated_sources=[(translated(p,b),b,c) for p,b,c in sources]
    if not all(shutil.which(x) for x in ("as","objcopy","readelf")):
        print("SKIP: GNU binutils unavailable; PM assembly structure only")
        return
    with tempfile.TemporaryDirectory(prefix="pal-pm-asm-") as tmp:
        for asm,bits,expected in translated_sources:
            src=Path(tmp)/f"pm{bits}.s"
            obj=src.with_suffix(".o")
            binary=src.with_suffix(".bin")
            src.write_text(asm)
            subprocess.run(["as","--32","-o",str(obj),str(src)],check=True)
            subprocess.run(["objcopy","-O","binary","-j",".text",str(obj),str(binary)],check=True)
            actual=binary.read_bytes().hex()
            assert actual==expected,(bits,actual,expected)
            rel=subprocess.check_output(["readelf","-rW",str(obj)],text=True)
            if bits==32:
                rows=re.findall(r"^([0-9a-f]+)\s+[0-9a-f]+\s+(R_386_\w+)\s+[0-9a-f]+\s+(\w+)",rel,re.M)
                assert [(int(a,16),b,c) for a,b,c in rows]==[(6,"R_386_PC32","_pal_vdd_pm_reply_native")],rel
            else:
                assert "There are no relocations" in rel,rel
    print("PASS: PM bridges exact Win16 far call, local buffer, saved context, Win386 CF routing, terminal failure and sole C relocation")
if __name__=="__main__":
    main()
