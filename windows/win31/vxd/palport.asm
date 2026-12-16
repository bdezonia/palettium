; SPDX-License-Identifier: Apache-2.0
; Opt-in non-video diagnostic port, never a display driver.
.386p
.model flat
extrn _pal_port_control:near
extrn _pal_port_reply:near
extrn _pal_port_event:near

_LDATA segment dword public use32 'DATA'
public PAL_DDB
PAL_DDB label byte
    dd 0
    dw 030ah
    dw 0
    db 1,0
    dw 0
    db 'PALPORAW'
    dd 07fffffffh
    dd offset flat:PAL_CONTROL
    dd 0,0,0,0,0,0,0
PAL_STATE dd 15 dup(0) ; 60 bytes, native size checked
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
    call _pal_port_control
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
    call _pal_port_reply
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
; Device_Init only. Install fixed non-video port. No untrap service.
; VMM carry is the result of Install_IO_Handler; global enable has
; no success code. DOS IN plus callback counters verify actual trap.
public _pal_port_native_install
_pal_port_native_install proc near
    pushfd
    pushad
    cld
    mov edx,0e9h
    call port_ip
port_ip:
    pop esi
    add esi,PAL_IO-port_ip
    int 20h
    dd 00010096h
    mov eax,0
    jc short install_done
    mov edx,0e9h
    int 20h
    dd 00010097h
    mov eax,1
install_done:
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_port_native_install endp

; EAX=payload/result, EBX=VM, ECX=IOType, EDX=port, EBP=client frame.
; No frame mutation or I/O instructions. Restore native regs/flags,
; changing only EAX to the C return result.
PAL_IO proc near
    pushfd
    pushad
    cld
    push edx
    push ecx
    push ebx
    push eax
    push offset flat:PAL_STATE
    call _pal_port_event
    add esp,20
    mov [esp+28],eax
    popad
    popfd
    ret
PAL_IO endp

public _pal_port_native_local
_pal_port_native_local proc near
    pushfd
    pushad
    cld
    mov ebx,[esp+40]
    mov edx,0e9h
    int 20h
    dd 00010098h
    popad
    popfd
    ret
_pal_port_native_local endp
_LTEXT ends
end
