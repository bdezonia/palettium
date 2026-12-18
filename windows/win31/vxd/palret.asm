; SPDX-License-Identifier: Apache-2.0
; Private V86 byte completion diagnostic, never a video driver.
.386p
.model flat
extrn _pal_ret_control:near
extrn _pal_ret_reply:near
extrn _pal_ret_fault:near

_LDATA segment dword public use32 'DATA'
public PAL_DDB
PAL_DDB label byte
    dd 0
    dw 030ah
    dw 0
    db 1,0
    dw 0
    db 'PALRTRAW'
    dd 07fffffffh
    dd offset flat:PAL_CONTROL
    dd 0,0,0,0,0,0,0
PAL_STATE dd 44 dup(0) ; 176 bytes, checked by C compile
_LDATA ends

_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public PAL_CONTROL
PAL_CONTROL proc near
    pushfd
    pushad
    cld
    push ebx
    cmp eax,1
    jne short no_query
    int 20h
    dd 00010003h               ; Get_Sys_VM_Handle
    mov edx,ebx
    mov eax,1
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
    call _pal_ret_control
    add esp,16
    pop ebx
    cmp eax,1
    je short init_failed
    cmp eax,2
    jne short control_ok
    mov eax,2fh
    ; Relative address of actual adjacent callback; no pointer fixup.
    call query_ip
query_ip:
    pop esi
    add esi,PAL_INT2F-query_ip
    int 20h
    dd 00010041h               ; Hook_V86_Int_Chain
    jc short init_failed
control_ok:
    popad
    popfd
    clc
    ret
init_failed:
    popad
    popfd
    stc
    ret
PAL_CONTROL endp

; VMM passes EBX=VM handle, EBP=client frame. Preserve native regs,
; return CF set for every other multiplex request; don't alter VM flags.
PAL_INT2F proc near
    pushfd
    pushad
    cld
    push ebp
    push ebx
    push offset flat:PAL_STATE
    call _pal_ret_reply
    add esp,12
    test eax,eax
    jz short chain
    popad
    popfd
    clc
    ret
chain:
    popad
    popfd
    stc
    ret
PAL_INT2F endp
; Fixed non-video D0h page hook, VMM does NOT supply client EBP.
public _pal_ret_native_hook
_pal_ret_native_hook proc near
    pushfd
    pushad
    cld
    mov eax,0d0h
    call hook_ip
hook_ip:
    pop esi
    add esi,PAL_FAULT-hook_ip
    int 20h
    dd 00010071h
    setnc al
    movzx eax,al
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_ret_native_hook endp

PAL_FAULT proc near
    pushfd
    pushad
    cld
    push ebx
    push eax
    push offset flat:PAL_STATE
    call _pal_ret_fault
    add esp,12
    cmp eax,1
    jne short fatal
    popad
    popfd
    ret
fatal:
    popad
    popfd
    cld
    xor eax,eax
    xor esi,esi
fatal_loop:
    int 20h
    dd 000100beh
    jmp short fatal_loop
PAL_FAULT endp
_LTEXT ends
end
