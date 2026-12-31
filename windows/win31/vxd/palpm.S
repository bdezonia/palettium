/* SPDX-License-Identifier: Apache-2.0
 * PALPM standalone Win3.1 lab. No hooks, I/O or guest pointers.
 * EBP is the VMM-provided client register frame. All data are constant.
 * The packer places the sample at page 1 immediately after the DDB. */
.intel_syntax noprefix
.code32
.text
.org 16
control:
    clc
    ret
.org 32
api:
    pushfd
    pushad
    cld
    or DWORD PTR [ebp+44],1
    cmp DWORD PTR [ebp],0
    jne done
    mov eax,[ebp+28]
    cmp eax,0x50470102
    je read_block
    cmp eax,0x50470101
    jne done
    cmp DWORD PTR [ebp+4],2
    jne query
    mov eax,[ebp+16]
    or eax,[ebp+24]
    or eax,[ebp+20]
    jne done
    mov DWORD PTR [ebp+28],0x50470100
    mov DWORD PTR [ebp+16],0x50414c47
    mov DWORD PTR [ebp+24],0x10002
    mov DWORD PTR [ebp+20],24
    mov DWORD PTR [ebp+4],8889
    mov DWORD PTR [ebp],192
    jmp accept
query:
    cmp DWORD PTR [ebp+16],0x87654321
    jne done
    cmp DWORD PTR [ebp+4],0
    jne done
    mov eax,[ebp+20]
    test eax,eax
    jz check_mode
    cmp eax,0x9876fedc
    jne done
check_mode:
    mov eax,[ebp+24]
    cmp eax,1
    ja done
    shl eax,16
    or eax,8889
    mov [ebp+4],eax
    mov DWORD PTR [ebp+28],0x50470100
    mov DWORD PTR [ebp+24],0x1234abcd
    mov DWORD PTR [ebp+20],0x9876fedc
    jmp accept
read_block:
    cmp DWORD PTR [ebp+16],0x87654321
    jne done
    cmp DWORD PTR [ebp+24],0x1234abcd
    jne done
    cmp DWORD PTR [ebp+20],0x9876fedc
    jne done
    mov eax,[ebp+4]
    cmp eax,8880
    ja done
    xor edx,edx
    mov ecx,24
    div ecx
    test edx,edx
    jnz done
    call anchor
anchor:
    pop esi
    add esi,4152-(anchor-control+16)
    add esi,[ebp+4]
    mov eax,[esi]
    mov [ebp+28],eax
    mov eax,[esi+4]
    mov [ebp+16],eax
    mov eax,[esi+8]
    mov [ebp+24],eax
    mov eax,[esi+12]
    mov [ebp+20],eax
    mov eax,[esi+16]
    mov [ebp+4],eax
    mov eax,[esi+20]
    mov [ebp],eax
accept:
    and DWORD PTR [ebp+44],-2
done:
    popad
    popfd
    ret
