#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Real resident source graph, GNU 32-bit relocatable audit, NOT OMF/LE.
No supplied stubs: all unresolved symbols are the deliberate blockers.
The native entry instruction/relocation audits remain independent tests.
"""
from pathlib import Path
import os
import re
import shlex
import shutil
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
cc=shlex.split(os.environ.get("CC","cc"))
if not all(shutil.which(x) for x in (cc[0],"as","ld","nm")):
    print("SKIP: GNU resident link graph toolchain unavailable")
    raise SystemExit
vxd="windows/win31/vxd/"
sources=re.search(r"^SRC = (.+)$",(root/"makefiles/Makefile.videoregisters").read_text(),re.M)[1].split()
sources=[x for x in sources if not x.startswith("tests/")]
sources.extend(vxd+x for x in ("pal_v86_native.c","pal_vdd_native_pages.c","pal_vdd_crt.c","pal_vdd_selected_native.c"))
assert len(sources)==len(set(sources))
asmfiles=[vxd+x for x in ("palvddentry.asm","palvressvc.asm","palvfence.asm",
                           "palvswitch.asm","palvbus.asm","palvpublic.asm","palmemsvc.asm")]
import sys
sys.path.insert(0,str(root/"tools"))
from build_win31_vdd_raw import resident_sources, plan
assert set(resident_sources("et4k"))==set(sources+asmfiles)
assert set(resident_sources("vga"))=={x for x in sources+asmfiles if not x.startswith("hardware/tseng/")}
for board in ("vga","et4k"):
    commands,raw,rsp,link=plan(board,"selected.c","selected.asm")
    assert len(commands)==len(resident_sources(board))+2
    assert all("/vdd-raw/"+board+"/" in obj for _,obj in commands)
    assert len({obj for _,obj in commands})==len(commands)
    assert "export VDD_DDB.1" in link and "option nodefaultlibs" in link
    assert "segment class 'DATA' preload resident nondiscardable" in link
    assert raw.endswith("/PALVRAW.386") and rsp.endswith("/PALVRAW.LNK")
    assert all("file "+obj+"\n" in link for _,obj in commands)
p=subprocess.run([sys.executable,str(root/"tools/build_win31_vdd_raw.py"),"--board","vga"],
                 capture_output=True,text=True)
assert p.returncode!=0 and "no raw link attempted" in p.stderr
print("PASS: shared native raw-link source manifest, exact board separation, resident flags and mandatory provider preflight")
def translate(file):
    out=[".intel_syntax noprefix",".code32"]
    for raw in file.read_text().splitlines():
        line=raw.split(";",1)[0].strip()
        if not line or line in (".386p",".model flat","assume cs:_LTEXT","_LTEXT ends","_LDATA ends","end"):
            continue
        if line=="_LTEXT segment dword public use32 'CODE'": out.append(".text")
        elif line=="_LDATA segment dword public use32 'DATA'": out.append(".data")
        elif m:=re.fullmatch(r"extrn (\w+):near",line): out.append(".extern "+m[1])
        elif m:=re.fullmatch(r"public (\w+)",line): out.append(".globl "+m[1])
        elif m:=re.fullmatch(r"(\w+) (?:proc near|label (?:byte|dword))",line): out.append(m[1]+":")
        elif re.fullmatch(r"\w+ endp",line): continue
        elif re.fullmatch(r"\w+:",line): out.append(line)
        elif m:=re.fullmatch(r"db '([^']+)'",line): out.append('.ascii "'+m[1]+'"')
        else:
            assert re.fullmatch(r"(dd|dw|db|pushfd|pushad|cld|mov|movzx|push|pop|call|add|test|jz|jnz|jb|ja|cmp|je|jmp|popad|popfd|clc|ret|stc|jne|lea|xor|int|shr|setc|setnc|in|out|rep)( .+)?",line),line
            line=re.sub(r"\b([0-9][0-9a-fA-F]*)h\b",r"0x\1",line)
            line=re.sub(r"^dd offset flat:",".long ",line)
            line=re.sub(r"^dd ",".long ",line); line=re.sub(r"^dw ",".short ",line); line=re.sub(r"^db ",".byte ",line)
            out.append(line.replace(" short "," "))
    return "\n".join(out)+"\n"
with tempfile.TemporaryDirectory(prefix="pal-vdd-graph-") as tmp:
    tmp=Path(tmp)
    (tmp/"limits.h").write_text("#define CHAR_BIT __CHAR_BIT__\n#define UINT_MAX (__INT_MAX__*2U+1U)\n#define ULONG_MAX (__LONG_MAX__*2UL+1UL)\n#define INT_MAX __INT_MAX__\n#define LONG_MAX __LONG_MAX__\n")
    (tmp/"string.h").write_text("#include <stddef.h>\nvoid *memcpy(void *,const void *,size_t);\nvoid *memset(void *,int,size_t);\nvoid *memmove(void *,const void *,size_t);\nint memcmp(const void *,const void *,size_t);\n")
    sysinc=subprocess.check_output(cc+["-print-file-name=include"],text=True).strip()
    opts=["-m32","-ffreestanding","-fno-pie","-fno-stack-protector","-fleading-underscore",
          "-nostdinc","-isystem",sysinc,"-I"+str(tmp),"-std=c89","-Os",
          "-Wall","-Wextra","-Werror","-pedantic","-Iinclude","-Ihardware/vga_planar","-I"+vxd]
    generic=[]; extra=[]
    for i,source in enumerate(sources):
        obj=tmp/("c%d.o"%i)
        is_extra=source.startswith("hardware/tseng/")
        inc=["-Ihardware/tseng/et4000ax"] if is_extra else []
        subprocess.run(cc+opts+inc+["-c",source,"-o",str(obj)],cwd=root,check=True)
        (extra if is_extra else generic).append(obj)
    for i,source in enumerate(asmfiles):
        asm=tmp/("asm%d.s"%i); obj=asm.with_suffix(".o")
        asm.write_text(translate(root/source))
        subprocess.run(["as","--32","-o",str(obj),str(asm)],check=True)
        generic.append(obj)
    # Exact intentional blockers, no C runtime or other loose symbols.
    expected={"_pal_vdd_platform_config","PAL_VDD_CHECK_UPDATE_SOON_SVC"}
    for label,objects in (("base VGA",generic),("ET4000AX",generic+extra)):
        obj=tmp/"graph.o"
        subprocess.run(["ld","-m","elf_i386","-r","-o",str(obj)]+[str(x) for x in objects],check=True)
        undefined={l.split()[-1] for l in subprocess.check_output(["nm","-u",str(obj)],text=True).splitlines() if l.strip()}
        assert undefined==expected,(label,sorted(undefined-expected),sorted(expected-undefined))
        print(label+": unresolved: "+", ".join(sorted(undefined)))
    print("PASS: real 32-bit C/assembly resident graphs for base VGA and ET4000AX; two exact selected-platform/service blockers, no C runtime or other unresolved symbols")
