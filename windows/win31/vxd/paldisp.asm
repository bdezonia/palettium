; SPDX-License-Identifier: Apache-2.0
; DOS-window shell notification diagnostic.
.386p
.model flat
extrn _pal_post_probe_control:near
extrn _pal_post_probe_reply:near

_LDATA segment dword public use32 'DATA'
public PAL_DDB
PAL_DDB label byte
    dd 0
    dw 030ah
    dw 0
    db 1,0
    dw 0
    db 'PALDSRAW'
    dd 07fffffffh
    dd offset flat:PAL_CONTROL
    dd 0,0,0,0,0,0,0
PAL_STATE dd 25 dup(0) ; twenty-five DWORDs, checked by C compile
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
    call _pal_post_probe_control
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
    call _pal_post_probe_reply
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
; Callback ticket lookup uses the same stable state as control and query.
public _pal_post_probe_state
_pal_post_probe_state proc near
    mov eax,offset flat:PAL_STATE
    ret
_pal_post_probe_state endp
; VM handles come only from the VMM control callback.
public _pal_bda_high
_pal_bda_high proc near
    mov eax,[esp+4]
    mov eax,[eax+4]
    ret
_pal_bda_high endp
public _pal_bda_reentry
_pal_bda_reentry proc near
    pushfd
    pushad
    cld
    int 20h
    dd 00010006h
    mov [esp+28],ecx
    popad
    popfd
    ret
_pal_bda_reentry endp
public _pal_bda_current
_pal_bda_current proc near
    pushfd
    pushad
    cld
    int 20h
    dd 00010001h
    mov [esp+28],ebx
    popad
    popfd
    ret
_pal_bda_current endp
public _pal_bda_pte
_pal_bda_pte proc near
    pushfd
    pushad
    cld
    mov eax,[esp+40]
    shr eax,12
    mov ecx,[esp+44]
    push 0
    push ecx
    push 1
    push eax
    int 20h
    dd 00010061h
    add esp,16
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_bda_pte endp
; One high linear page, zero flags. The caller owns a successful lock.
public _pal_bda_lock_page
_pal_bda_lock_page proc near
    pushfd
    pushad
    cld
    mov eax,[esp+40]
    shr eax,12
    push 0
    push 1
    push eax
    int 20h
    dd 00010063h
    add esp,12
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_bda_lock_page endp
public _pal_bda_unlock_page
_pal_bda_unlock_page proc near
    pushfd
    pushad
    cld
    mov eax,[esp+40]
    shr eax,12
    push 0
    push 1
    push eax
    int 20h
    dd 00010064h
    add esp,12
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_bda_unlock_page endp
_LTEXT ends
end
