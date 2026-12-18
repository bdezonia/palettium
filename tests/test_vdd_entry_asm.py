#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Independent GNU as audit of the staged Win386 DDB and callback bridge.
No Watcom object/LE output, driver load or VMM call is performed.
"""
import re
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
SOURCE=ROOT/"windows/win31/vxd/palvddentry.asm"
SERVICES=(
    "GET_VERSION","PIF_STATE","GET_GRAB_RTN","HIDE_CURSOR",
    "SET_VM_TYPE","GET_MOD_TIME","SET_HCUR_TRACK","MSG_CLEAR",
    "MSG_FOREGROUND","MSG_BACKGROUND","MSG_TEXT","MSG_CURSOR",
    "QUERY_ACCESS","CHECK_UPDATE_SOON",
)
SVC_SYMBOLS=["PAL_VDD_"+s+"_SVC" for s in SERVICES]
CALLS=["_pal_vdd_control_dispatch_native","_pal_vdd_page_resolve_native",
       "_pal_vdd_io_dispatch_native","_pal_vdd_pm_dispatch_native"]
ENTRIES=["PAL_VDD_CONTROL","PAL_VDD_PAGE_FAULT","PAL_VDD_IO_TRAP","PAL_VDD_PM_API"]
APIS=["PAL_VDD_PM_API"]

def translate():
    out=[".intel_syntax noprefix",".code32"]
    externs=[]; publics=[]; entries=[]; labels=[]
    for raw in SOURCE.read_text().splitlines():
        line=raw.split(";",1)[0].strip()
        if not line or line in (".386p",".model flat","assume cs:_LTEXT",
                                 "_LDATA ends","_LTEXT ends","end"):
            continue
        if line=="_LDATA segment dword public use32 'DATA'":
            out.append(".section .data")
        elif line=="_LTEXT segment dword public use32 'CODE'":
            out.append(".text")
        elif m:=re.fullmatch(r"extrn (\w+):near",line):
            externs.append(m[1]); out.append(".extern "+m[1])
        elif m:=re.fullmatch(r"public (\w+)",line):
            publics.append(m[1]); out.append(".globl "+m[1])
        elif m:=re.fullmatch(r"(\w+) label (?:byte|dword)",line):
            labels.append(m[1]); out.append(m[1]+":")
        elif m:=re.fullmatch(r"(\w+) proc near",line):
            entries.append(m[1]); out.append(m[1]+":")
        elif re.fullmatch(r"\w+ endp",line):
            assert line.split()[0]==entries[-1]
        elif re.fullmatch(r"\w+:",line):
            out.append(line)
        elif m:=re.fullmatch(r"db '([^']+)'",line):
            out.append('.ascii "'+m[1]+'"')
        elif m:=re.fullmatch(r"dd offset flat:(\w+)",line):
            out.append(".long "+m[1])
        else:
            assert re.fullmatch(r"(dd|dw|db|pushfd|pushad|cld|mov|push|call|add|test|jz|cmp|je|jmp|popad|popfd|clc|ret|stc|jne|lea|xor|int)( .+)?",line),line
            line=re.sub(r"\b([0-9][0-9a-fA-F]*)h\b",r"0x\1",line)
            line=re.sub(r"^dd ",".long ",line)
            line=re.sub(r"^dw ",".short ",line)
            line=re.sub(r"^db ",".byte ",line)
            out.append(line)
    assert externs==CALLS+SVC_SYMBOLS
    assert labels==["VDD_DDB","PAL_VDD_SERVICES"]
    assert publics==labels+ENTRIES and entries==ENTRIES
    return "\n".join(out)+"\n"

def main():
    abi=(ROOT/"windows/win31/vxd/pal_vdd_abi.h").read_text()
    for i,name in enumerate(SERVICES):
        match=re.search(r"\bPAL_VDD_"+name+r"=(0x[0-9a-f]+)",abi)
        assert match and int(match[1],16)==i,name
    assert "PAL_VDD_SERVICE_COUNT=0x0e" in abi
    assert "#define PAL_VDD_DEVICE_ID 0x000au" in abi
    asm=translate()
    if not all(shutil.which(c) for c in ("as","objcopy","readelf")):
        print("SKIP: GNU binutils unavailable; VDD entry structure only")
        return
    with tempfile.TemporaryDirectory(prefix="pal-vdd-entry-") as tmp:
        src=Path(tmp)/"entry.s"; obj=src.with_suffix(".o")
        src.write_text(asm)
        subprocess.run(["as","--32","-o",str(obj),str(src)],check=True)
        blobs={}
        for sec in (".data",".text"):
            raw=Path(tmp)/(sec[1:]+".bin")
            subprocess.run(["objcopy","-O","binary","-j",sec,str(obj),str(raw)],check=True)
            blobs[sec]=raw.read_bytes()
        # Relocation addends for the table = 0; internal global table
        # address may be represented as section+0x38 or symbol+0.
        data=blobs[".data"]
        header=bytearray(56)
        struct.pack_into("<HHBBH8sI",header,4,0x030a,0x000a,1,0,0,b"VDD     ",0x28000000)
        struct.pack_into("<I",header,52,14)
        assert len(data)==112
        assert data[:48]==header[:48] and data[52:]==header[52:]+bytes(56)
        assert struct.unpack_from("<I",data,48)[0] in (0,56)
        rel=subprocess.check_output(["readelf","-rW",str(obj)],text=True)
        groups={}
        section=None
        for line in rel.splitlines():
            if m:=re.match(r"Relocation section '([^']+)'",line):
                section=m[1]; groups[section]=[]
            elif m:=re.match(r"^([0-9a-f]+)\s+[0-9a-f]+\s+(R_386_\w+)\s+[0-9a-f]+\s+(\S+)",line):
                groups[section].append((int(m[1],16),m[2],m[3]))
        assert set(groups)=={".rel.data",".rel.text"},rel
        data_rels=groups[".rel.data"]
        assert data_rels[:2]==[(24,"R_386_32","PAL_VDD_CONTROL"),(32,"R_386_32",APIS[0])] and data[28:32]==bytes(4)
        assert data_rels[2] in ((48,"R_386_32","PAL_VDD_SERVICES"),(48,"R_386_32",".data"))
        assert data_rels[3:]==[(56+4*i,"R_386_32",s) for i,s in enumerate(SVC_SYMBOLS)]
        # Exact code bytes fixture, including branch displacements.
        expected=bytes.fromhex(
            "9c60fc89e050e8fcffffff83c40485c0740783f8017406eb4d"
            "619df8c3619df9c3"
            "9c60fc5350e8fcffffff83c40883f8017533619dc3"
            "9c60fc8d44241c52515350e8fcffffff83c41083f8017518619dc3"
            "9c60fc5553e8fcffffff83c40883f8017503619dc3"
            "619dfc31c031f6cd20be000100ebf8")
        assert blobs[".text"]==expected,(blobs[".text"].hex(),expected.hex())
        assert groups[".rel.text"]==[(i,"R_386_PC32",s) for i,s in zip(
            [7,39,66,87],CALLS)],rel
    print("PASS: 56-byte Win3.1 DDB, fourteen exact service relocations, distinct control/page/I/O/PM return and fatal paths")

if __name__=="__main__":
    main()
