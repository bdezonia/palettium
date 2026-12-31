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
if not all(shutil.which(x) for x in (cc[0],"as","ld","nm","objcopy","readelf")):
    print("SKIP: GNU resident link graph toolchain unavailable")
    raise SystemExit
vxd="windows/win31/vxd/"
sources=re.search(r"^SRC = (.+)$",(root/"makefiles/Makefile.videoregisters").read_text(),re.M)[1].split()
sources=[x for x in sources if not x.startswith("tests/")]
sources.extend(vxd+x for x in ("pal_v86_native.c","pal_vdd_native_pages.c","pal_vdd_crt.c","pal_vdd_selected_native.c","pal_vdd_platform_native.c","pal_vdd_lab_trace.c"))
assert len(sources)==len(set(sources))
asmfiles=[vxd+x for x in ("palvddentry.asm","palvressvc.asm","palvfence.asm",
                           "palvswitch.asm","palvpost.asm","palvtimer.asm","palvbus.asm","palvpublic.asm","palvinst.asm","palmemsvc.asm")]
import sys
sys.path.insert(0,str(root/"tools"))
from build_win31_vdd_raw import resident_sources, plan, LAB_UPDATE, GUEST_CLOCK, GUEST_PAGE, ET_BOARD, VGA_BOARD
assert set(resident_sources("et4k"))==set(sources+asmfiles)-{VGA_BOARD}
assert set(resident_sources("vga"))=={x for x in sources+asmfiles if not x.startswith("hardware/tseng/") and x!=ET_BOARD}
for board in ("vga","et4k"):
    guest,graw,grsp,glink=plan(board,LAB_UPDATE,private=True)
    assert graw=="build/vdd-guest/"+board+"/PALGRAW.386"
    assert "PALVRAW" not in glink and grsp.endswith("/PALGRAW.LNK")
    assert all("-dPAL_PRIVATE_GUEST_LAB" in cmd for cmd,_ in guest if cmd[0]=="wcc386")
    commands,raw,rsp,link=plan(board,LAB_UPDATE)
    assert len(commands)==len(resident_sources(board))+1
    assert [cmd[-1] for cmd,_ in guest]==[cmd[-1] for cmd,_ in commands]+[GUEST_CLOCK,GUEST_PAGE]
    assert "file "+guest[-1][1]+"\n" in glink and GUEST_CLOCK not in resident_sources(board)
    assert all("/vdd-raw/"+board+"/" in obj for _,obj in commands)
    assert len({obj for _,obj in commands})==len(commands)
    assert "export VDD_DDB.1" in link and "option nodefaultlibs" in link
    assert "segment class 'DATA' preload resident nondiscardable" in link
    assert raw.endswith("/PALVRAW.386") and rsp.endswith("/PALVRAW.LNK")
    assert all("file "+obj+"\n" in link for _,obj in commands)
    assert all("-dPAL_VDD_BOARD_"+("ET4K" if board=="et4k" else "VGA") in c
               for c,_ in commands if c[0]=="wcc386")
    traced,_,_,_=plan(board,LAB_UPDATE,True)
    assert all(("-dPAL_VDD_LAB_TRACE" in cmd)==(cmd[0]=="wcc386") for cmd,_ in traced)
    assert all("-dPAL_VDD_LAB_TRACE" not in cmd for cmd,_ in commands)
    serial,_,_,_=plan(board,LAB_UPDATE,True,True)
    assert all(("-dPAL_VDD_LAB_COM2" in cmd)==(cmd[0]=="wcc386") for cmd,_ in serial)
    assert all("-dPAL_VDD_LAB_COM2" not in cmd for cmd,_ in traced)
    try:
        plan(board, "strict-provider.asm",True)
    except ValueError:
        pass
    else:
        raise AssertionError("diagnostic enabled on strict link")
p=subprocess.run([sys.executable,str(root/"tools/build_win31_vdd_raw.py"),"--board","vga"],
                 capture_output=True,text=True)
assert p.returncode!=0 and "no raw link attempted" in p.stderr
print("PASS: shared native raw-link source manifest, exact selected board separation, resident flags and strict/lab preflight")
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
            assert re.fullmatch(r"(dd|dw|db|pushfd|pushad|cli|cld|mov|movzx|push|pop|call|add|test|jz|jnz|jb|jc|ja|cmp|je|jmp|popad|popfd|clc|ret|stc|jne|lea|xor|int|shr|setc|setnc|setnz|in|out|rep)( .+)?",line),line
            line=re.sub(r"\b([0-9][0-9a-fA-F]*)h\b",r"0x\1",line)
            line=re.sub(r"^dd offset flat:",".long ",line)
            line=re.sub(r"^dd ",".long ",line); line=re.sub(r"^dw ",".short ",line); line=re.sub(r"^db ",".byte ",line)
            out.append(line.replace(" short "," "))
    return "\n".join(out)+"\n"
with tempfile.TemporaryDirectory(prefix="pal-vdd-graph-") as tmp:
    tmp=Path(tmp)
    (tmp/"limits.h").write_text("#define CHAR_BIT __CHAR_BIT__\n#define UINT_MAX (__INT_MAX__*2U+1U)\n#define ULONG_MAX (__LONG_MAX__*2UL+1UL)\n#define INT_MAX __INT_MAX__\n#define LONG_MAX __LONG_MAX__\n")
    # Deliberately give the header-declared memory functions distinct linker
    # names, as Watcom does under -ecc. This catches definitions that omit
    # the same header as their callers. GNU is only a name/graph proxy,
    # NOT verification of Watcom's register calling convention.
    (tmp/"string.h").write_text(
        "#include <stddef.h>\n"
        'void *memcpy(void *,const void *,size_t) __asm__("memcpy_");\n'
        'void *memset(void *,int,size_t) __asm__("memset_");\n'
        'void *memmove(void *,const void *,size_t) __asm__("memmove_");\n'
        'int memcmp(const void *,const void *,size_t) __asm__("memcmp_");\n')
    sysinc=subprocess.check_output(cc+["-print-file-name=include"],text=True).strip()
    opts=["-m32","-ffreestanding","-fno-pie","-fno-stack-protector","-fleading-underscore",
          "-nostdinc","-isystem",sysinc,"-I"+str(tmp),"-std=c89","-Os",
          "-Wall","-Wextra","-Werror","-pedantic","-Iinclude","-Ihardware/vga_planar","-I"+vxd]
    # Audit the private clock in isolation without rebuilding the full graph.
    clock=tmp/"clock.o"
    (tmp/"clock.s").write_text(translate(root/GUEST_CLOCK))
    subprocess.run(["as","--32","-o",str(clock),str(tmp/"clock.s")],check=True)
    subprocess.run(["objcopy","-O","binary","-j",".text",str(clock),str(tmp/"clock.bin")],check=True)
    assert (tmp/"clock.bin").read_bytes()==bytes.fromhex(
        "9c60fc cd20 cf000100 8944241c 619dc3 "
        "9c60fc cd20 c1000100 0f95c0 0fb6c0 8944241c 619dc3")
    page=tmp/"page.o"
    (tmp/"page.s").write_text(translate(root/GUEST_PAGE))
    subprocess.run(["as","--32","-o",str(page),str(tmp/"page.s")],check=True)
    subprocess.run(["objcopy","-O","binary","-j",".text",str(page),str(tmp/"page.bin")],check=True)
    assert (tmp/"page.bin").read_bytes()==bytes.fromhex(
        "9c60fc 8b442428 8b4c242c 6a00 6a00 6a01 68b8000000 5150 cd205d000100 83c418 8944241c 619dc3 "
        "9c60fc 8b5c2428 6a00 6a07 6a00 6af8 6a01 68b8000000 53 cd2060000100 83c41c 8944241c 619dc3 "
        "9c60fc cd206a000100 8944241c 619dc3")
    def undefined_names(path):
        return {line.split()[-1] for line in subprocess.check_output(["nm","-u",str(path)],text=True).splitlines()}
    for board in ("VGA","ET4K"):
        for private in (False,True):
            platform=tmp/"platform.o"
            defines=["-DPAL_VDD_BOARD_"+board]+(["-DPAL_PRIVATE_GUEST_LAB"] if private else [])
            subprocess.run(cc+opts+defines+["-c",vxd+"pal_vdd_platform_native.c","-o",str(platform)],cwd=root,check=True)
            names=undefined_names(platform)
            services={"_pal_guest_system_ms","_pal_ret_native_debug","_pal_b8_map","_pal_b8_close","_pal_b8_nul"}
            assert names & services == (services if private else set())
            if private:
                pair=tmp/"clock-platform.o"
                subprocess.run(["ld","-m","elf_i386","-r","-o",str(pair),str(platform),str(clock),str(page)],check=True)
                assert undefined_names(pair)==names-services
    print("PASS: B800 map/close/NUL, clock and debugger bytes, VGA and ET4000AX private linkage, system-only isolation")
    if sys.argv[1:] in (["--clock-only"],["--private-only"]):
        raise SystemExit
    asm_objects=[]
    for i,source in enumerate(asmfiles+[LAB_UPDATE]):
        asm=tmp/("asm%d.s"%i); obj=asm.with_suffix(".o")
        asm.write_text(translate(root/source))
        subprocess.run(["as","--32","-o",str(obj),str(asm)],check=True)
        asm_objects.append(obj)
    lab=asm_objects.pop()
    # Audit the full-frame dispatch and terminal refusal in the lab entry.
    subprocess.run(["objcopy","-O","binary","-j",".text",str(lab),str(tmp/"lab.bin")],check=True)
    assert (tmp/"lab.bin").read_bytes()==bytes.fromhex("9c60fc89e0506a0de8fcffffff83c40883f8017503619dc3619dfce8fcffffff31c0be00000000cd20be000100ebf8")
    subprocess.run(["objcopy","-O","binary","-j",".data",str(lab),str(tmp/"lab-data.bin")],check=True)
    assert (tmp/"lab-data.bin").read_bytes()==b"Palettium lab: VDD Check_Update_Soon is unsupported\0"
    report=subprocess.check_output(["readelf","-rW",str(lab)],text=True)
    assert re.search(r"00000009\s+\S+\s+R_386_PC32\s+\S+\s+_pal_vdd_public_dispatch_native",report)
    assert re.search(r"00000023\s+\S+\s+R_386_32\s+\S+\s+(?:\.data|PAL_VDD_UPDATE_MESSAGE)",report)
    assert re.search(r"0000001c\s+\S+\s+R_386_PC32\s+\S+\s+_pal_vdd_lab_update_stop",report)
    for board,label,trace in (("vga","base VGA",False),("et4k","ET4000AX",False),
                              ("vga","base VGA trace",True),("et4k","ET4000AX trace",True),
                              ("vga","base VGA COM2",True),("et4k","ET4000AX COM2",True)):
        objects=[]
        for i,source in enumerate(resident_sources(board)):
            if not source.endswith(".c"): continue
            obj=tmp/("%s-c%d.o"%(board,i))
            inc=["-Ihardware/tseng/et4000ax"] if board=="et4k" else []
            define="-DPAL_VDD_BOARD_"+("ET4K" if board=="et4k" else "VGA")
            subprocess.run(cc+opts+inc+(["-DPAL_VDD_LAB_COM2"] if "COM2" in label else [])+([ "-DPAL_VDD_LAB_TRACE"] if trace else [])+[define,"-c",source,"-o",str(obj)],cwd=root,check=True)
            objects.append(obj)
        obj=tmp/"graph.o"
        modes=((True,set()),) if trace else ((False,{"PAL_VDD_CHECK_UPDATE_SOON_SVC"}),(True,set()))
        for include_lab,expected in modes:
            subprocess.run(["ld","-m","elf_i386","-r","-o",str(obj)]+[str(x) for x in objects+asm_objects+([lab] if include_lab else [])],check=True)
            undefined={l.split()[-1] for l in subprocess.check_output(["nm","-u",str(obj)],text=True).splitlines() if l.strip()}
            assert undefined==expected,(label,sorted(undefined-expected),sorted(expected-undefined))
            defined={l.split()[-1] for l in subprocess.check_output(
                ["nm","--defined-only",str(obj)],text=True).splitlines() if l.strip()}
            assert {"memcpy_","memset_","memmove_","memcmp_"} <= defined
            assert not {"_memcpy","_memset","_memmove","_memcmp"} & defined
            assert ("_pal_vdd_lab_mark" in defined)==trace
            assert ("_pal_vdd_lab_event" in defined)==("COM2" in label)
            print(label+(" LAB: " if include_lab else " strict: ")+("unresolved: "+", ".join(sorted(undefined)) if undefined else "fully resolved (full-screen ordinal 0Dh)"))
    print("PASS: real 32-bit selected native graphs, only unqualified update service in strict mode; LAB graph linked with checked full-screen return and terminal refusal")
