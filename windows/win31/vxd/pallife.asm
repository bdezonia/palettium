; SPDX-License-Identifier: Apache-2.0
; Opt-in lifecycle diagnostic, not a video device or hook installer.
.386p
.model flat
extrn _pal_life_step:near

_LDATA segment dword public use32 'DATA'
public PAL_DDB
PAL_DDB label byte
    dd 0
    dw 030ah
    dw 0
    db 1,0
    dw 0
    db 'PALLIFE '
    dd 07fffffffh
    dd offset flat:PAL_CONTROL
    dd 0,0,0,0,0,0,0
PAL_STATE dd 0,0,0,0
_LDATA ends

_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public PAL_CONTROL
PAL_CONTROL proc near
    pushfd
    pushad
    cld
    push ebx                   ; original notification handle
    cmp eax,1
    jne short no_query
    int 20h
    dd 00010003h               ; Get_Sys_VM_Handle
    mov edx,ebx
    mov eax,1                  ; do not rely on service preserving EAX
    jmp short args_ready
no_query:
    xor edx,edx
args_ready:
    mov ebx,[esp]
    push edx
    push ebx
    push eax
    push offset flat:PAL_STATE
    cld
    call _pal_life_step
    add esp,16
    pop ebx
    cmp eax,1
    je short life_failed
    cmp eax,2
    jne short life_ok
    ; One MB_OK message to the guest VM from VM_Init only.
    ; No completion callback, no retry, no modal fallback.
    xor eax,eax
    xor edx,edx
    xor esi,esi
    xor edi,edi
    call note_ptr
    db 'PALLIFE v0228: system and DOS VM lifecycle PASS',0
note_ptr:
    pop ecx                    ; linear text address in resident code
    int 20h
    dd 00170004h               ; SHELL_Message
life_ok:
    popad
    popfd
    clc
    ret
life_failed:
    popad
    popfd
    stc
    ret
PAL_CONTROL endp
_LTEXT ends
end
