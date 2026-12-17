#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Strict MASM syntax translation, exact code including fixed event
service ordinals, callback args and failure path. Not native OMF/LE.
"""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

SOURCE=Path(__file__).resolve().parents[1]/"windows/win31/vxd/palvswitch.asm"
CODE={
    "_pal_vdd_os_schedule_switch":"9c60fc8b542428be00000000cd200e0001008974241c619dc3",
    "_pal_vdd_os_cancel_switch":"9c60fc8b742428cd2012000100619dc3",
    "PAL_VDD_SWITCH_EVENT":"9c60fc5253e8fcffffff83c40883f8017503619dc3619dfc31c031f6cd20be000100ebf8",
}
def translate():
    out=[".intel_syntax noprefix",".code32",".text"]
    public=[]; entries=[]; externs=[]
    for raw in SOURCE.read_text().splitlines():
        line=raw.split(";",1)[0].strip()
        if not line or line in (".386p",".model flat",
                "_LTEXT segment dword public use32 'CODE'","assume cs:_LTEXT",
                "_LTEXT ends","end"):
            continue
        if m:=re.fullmatch(r"extrn (\w+):near",line):
            externs.append(m[1]); out.append(".extern "+m[1])
        elif m:=re.fullmatch(r"public (\w+)",line):
            public.append(m[1]); out.append(".globl "+m[1])
        elif m:=re.fullmatch(r"(\w+) proc near",line):
            entries.append(m[1]); out.append(m[1]+":")
        elif m:=re.fullmatch(r"(\w+) endp",line):
            assert m[1]==entries[-1]
        elif line in ("switch_fatal:","switch_stop:"):
            out.append(line)
        else:
            assert re.fullmatch(r"(push|pushfd|pushad|cld|mov|int|dd|call|add|cmp|jne|popad|popfd|ret|xor|jmp)( .+)?",line),line
            line=re.sub(r"\b([0-9][0-9a-fA-F]*)h\b",r"0x\1",line)
            line=re.sub(r"^dd ",".long ",line)
            line=line.replace("offset flat:","offset ").replace(" short "," ")
            out.append(line)
    assert entries==public==list(CODE)
    assert externs==["_pal_vdd_switch_event_native"]
    return "\n".join(out)+"\n"

def main():
    asm=translate()
    if not all(shutil.which(x) for x in ("as","objcopy","readelf")):
        print("SKIP: GNU binutils unavailable; event assembly structure only")
        return
    with tempfile.TemporaryDirectory(prefix="pal-switch-asm-") as tmp:
        src=Path(tmp)/"event.s"; obj=src.with_suffix(".o"); raw=src.with_suffix(".bin")
        src.write_text(asm)
        subprocess.run(["as","--32","-o",str(obj),str(src)],check=True)
        subprocess.run(["objcopy","-O","binary","-j",".text",str(obj),str(raw)],check=True)
        assert raw.read_bytes().hex()=="".join(CODE.values()),raw.read_bytes().hex()
        rel=subprocess.check_output(["readelf","-rW",str(obj)],text=True)
        rows=re.findall(r"^([0-9a-f]+)\s+[0-9a-f]+\s+(R_386_\w+)\s+[0-9a-f]+\s+(\w+)",rel,re.M)
        callback=sum(len(bytes.fromhex(CODE[k])) for k in list(CODE)[:2])
        assert [(int(a,16),b,c) for a,b,c in rows]==[
            (8,"R_386_32","PAL_VDD_SWITCH_EVENT"),
            (callback+6,"R_386_PC32","_pal_vdd_switch_event_native")],rel
    print("PASS: fixed global event schedule/cancel ordinals, callback ticket ABI, exact bytes and fixed relocations")
if __name__=="__main__":
    main()
