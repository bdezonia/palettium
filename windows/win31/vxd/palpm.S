/* SPDX-License-Identifier: Apache-2.0
 * PALPM standalone Win3.1 lab. Opt-in VM timer, no guest-supplied pointers.
 * EBP is the VMM-provided client register frame. One opt-in DOS snapshot.
 * The packer places the sample at page 1 immediately after the DDB. */
.intel_syntax noprefix
.code32
.text
.equ SLOT, 13312
.equ OWNER, 0
.equ NEXT, 4
.equ TICKET, 8
.equ READY, 12
.equ DATA, 16
.equ SOURCE,8920
.equ VM,8924
.org 16
control:
    jmp auto_control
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
    cmp DWORD PTR [ebp+4],3
    je discover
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
    cmp DWORD PTR [ebp+16],0x444f5331
    je dos_query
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
    cmp DWORD PTR [ebp+16],0x444f5331
    je dos_read
    cmp DWORD PTR [ebp+16],0x87654321
    jne done
    cmp DWORD PTR [ebp+24],0x1234abcd
    jne done
    cmp DWORD PTR [ebp+20],0x9876fedc
    jne done
    call anchor
anchor:
    pop esi
    add esi,4152-(anchor-control+16)
copy_block:
    mov eax,[ebp+4]
    cmp eax,8880
    ja done
    xor edx,edx
    mov ecx,24
    div ecx
    test edx,edx
    jnz done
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

/* One logical stream. The VMM VM handle is kept private. The monotonically
 * assigned ticket invalidates every old read before the first write. */
discover:
    mov eax,[ebp+16]
    or eax,[ebp+24]
    or eax,[ebp+20]
    jne done
    jmp dos_info
dos_query:
    cmp DWORD PTR [ebp+4],0
    jne done
    cmp DWORD PTR [ebp+24],1
    ja done
dos_info:
    call slot_ptr
    cmp DWORD PTR [esi+READY],1
    jne done
    mov eax,[esi+TICKET]
    mov [ebp+20],eax
    mov DWORD PTR [ebp+16],0x444f5331
    mov DWORD PTR [ebp+28],0x50470100
    mov eax,8889
    cmp DWORD PTR [ebp+24],0
    je info_size
    or eax,0x10000
info_size:
    mov [ebp+4],eax
    mov DWORD PTR [ebp+24],1
    jmp accept
dos_read:
    call slot_ptr
    cmp DWORD PTR [esi+READY],1
    jne done
    cmp DWORD PTR [ebp+24],1
    jne done
    mov eax,[esi+TICKET]
    cmp [ebp+20],eax
    jne done
    add esi,DATA
    jmp copy_block
slot_ptr:
    call slot_anchor
slot_anchor:
    pop esi
    add esi,SLOT-(slot_anchor-control+16)
    ret

/* V86 DDB entry, never the protected mode API. A complete ordered
 * sequence of six-byte fragments is required before visibility. */
.org 1024
v86_api:
    pushfd
    pushad
    cld
    cmp WORD PTR [ebp+28],0x5036
    jne v86_done
    cmp WORD PTR [ebp+16],0x444f
    jne v86_done
    mov WORD PTR [ebp+28],0
    test DWORD PTR [ebp+44],0x20000
    jz v86_done
    test ebx,ebx
    jz v86_done
    call slot_ptr
    movzx ecx,WORD PTR [ebp+24]
    cmp ecx,0xffff
    je hello
    cmp ecx,0xfff0
    jae auto_cmd
    cmp DWORD PTR [esi+VM],0
    jne v86_done
    cmp ecx,8886
    ja v86_done
    test ecx,ecx
    jnz continuation
    cmp DWORD PTR [esi+TICKET],-1
    je v86_done
    mov DWORD PTR [esi+READY],0
    inc DWORD PTR [esi+TICKET]
    mov DWORD PTR [esi+SOURCE],0
    mov [esi+OWNER],ebx
    mov DWORD PTR [esi+NEXT],0
continuation:
    cmp [esi+OWNER],ebx
    jne v86_done
    cmp [esi+NEXT],ecx
    jne v86_done
    mov ax,[ebp+20]
    mov [esi+ecx+DATA],ax
    mov ax,[ebp+4]
    mov [esi+ecx+DATA+2],al
    cmp ecx,8886
    je publish
    mov [esi+ecx+DATA+3],ah
    mov ax,[ebp]
    mov [esi+ecx+DATA+4],ax
    add DWORD PTR [esi+NEXT],6
    jmp hello
publish:
    mov [esi+SOURCE],ebx
    mov DWORD PTR [esi+OWNER],0
    mov DWORD PTR [esi+NEXT],0
    mov DWORD PTR [esi+READY],1
hello:
    mov WORD PTR [ebp+28],0x3652
v86_done:
    popad
    popfd
    ret

.include "windows/win31/vxd/palauto.inc"
