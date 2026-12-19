#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Independent GAS byte/relocation audit of the original ring-0 thunks."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import struct

ROOT = Path(__file__).resolve().parents[1]
names = ["GET_VERSION","PIF_STATE","GET_GRAB_RTN","HIDE_CURSOR","SET_VM_TYPE",
         "GET_MOD_TIME","SET_HCUR_TRACK","MSG_CLEAR","MSG_FOREGROUND",
         "MSG_BACKGROUND","MSG_TEXT","MSG_CURSOR","QUERY_ACCESS"]
expected = ["PAL_VDD_"+n+"_SVC" for n in names]
source = ROOT/"windows/win31/vxd/palvpublic.asm"
lines = [".intel_syntax noprefix",".code32",".text"]
publics=[]; entries=[]; externals=[]
for raw in source.read_text().splitlines():
    line=raw.split(";",1)[0].strip()
    if not line or line in (".386p",".model flat","_LTEXT segment dword public use32 'CODE'",
                            "assume cs:_LTEXT","_LTEXT ends","end"):
        continue
    if m:=re.fullmatch(r"public (\w+)",line):
        publics.append(m[1]); lines.append(".globl "+m[1])
    elif m:=re.fullmatch(r"extrn (\w+):near",line):
        externals.append(m[1]); lines.append(".extern "+m[1])
    elif m:=re.fullmatch(r"(\w+) proc near",line):
        entries.append(m[1]); lines.append(m[1]+":")
    elif re.fullmatch(r"\w+ endp",line):
        assert line.split()[0]==entries[-1]
    elif re.fullmatch(r"public_\w+:",line):
        lines.append(line)
    else:
        assert re.fullmatch(r"(pushfd|pushad|mov|push|jmp|cld|call|add|cmp|jne|popad|popfd|ret|xor|int|dd)( .+)?",line),line
        line=re.sub(r"\b([0-9][0-9a-fA-F]*)h\b",r"0x\1",line)
        lines.append(re.sub(r"^dd ",".long ",line.replace(" short "," ")))
grab="PAL_VDD_LAB_GRAB_UNAVAILABLE"
getter="_pal_vdd_lab_grab_address"
assert publics==entries==expected+[grab,getter]
assert externals==["_pal_vdd_public_dispatch_native"]
if not all(shutil.which(x) for x in ("as","objcopy","nm","readelf")):
    print("SKIP: binutils unavailable; ring-0 thunk structure only")
    raise SystemExit
with tempfile.TemporaryDirectory() as tmp:
    asm=Path(tmp)/"public.s"; obj=asm.with_suffix(".o"); raw=asm.with_suffix(".bin")
    asm.write_text("\n".join(lines)+"\n")
    subprocess.run(["as","--32","-o",str(obj),str(asm)],check=True)
    subprocess.run(["objcopy","-O","binary","-j",".text",str(obj),str(raw)],check=True)
    blob=raw.read_bytes()
    sym={row.split()[-1]:int(row.split()[0],16) for row in
         subprocess.check_output(["nm","-n",str(obj)],text=True).splitlines() if len(row.split())==3}
    common=sym["public_call"]
    for i,name in enumerate(expected):
        off=sym[name]
        assert blob[off:off+7]==bytes.fromhex("9c6089e0506a")+bytes([i])
        pos=off+7
        if blob[pos]==0xeb: dest=pos+2+struct.unpack_from("b",blob,pos+1)[0]
        else:
            assert blob[pos]==0xe9
            dest=pos+5+struct.unpack_from("<i",blob,pos+1)[0]
        assert dest==common
    # call relocation, cdecl pop, exact completion value and fatal branch.
    assert blob[common:sym[grab]]==bytes.fromhex("fce8fcffffff83c40883f8017503619dc3619dfc31c031f6cd20be000100ebf8")
    rel=subprocess.check_output(["readelf","-rW",str(obj)],text=True)
    assert blob[sym[grab]:]==bytes.fromhex("c3b800000000c3")
    assert sym[getter]==sym[grab]+1
    assert "contains 2 entries" in rel and "_pal_vdd_public_dispatch_native" in rel
    assert re.search(r"%08x\s+\S+\s+R_386_32\s+\S+\s+%s" %
                     (sym[getter]+1,grab),rel)
    # Execute the exact callback byte conceptually: near return, no
    # flags, registers, hardware or VM memory touched. Getter's
    # relocated immediate must be the callback, not a service stub.
print("PASS: thirteen ring-0 VDD thunks, exact ordinals, frame preservation, result and fatal paths; lab grab no-effect return and exact address relocation")
