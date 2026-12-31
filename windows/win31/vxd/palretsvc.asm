; SPDX-License-Identifier: Apache-2.0
; Fixed D0000 diagnostic page. No physical mapping or MMIO.
.386p
.model flat
_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public _pal_ret_native_query
public _pal_ret_native_assign
public _pal_ret_native_current
public _pal_ret_native_pte
public _pal_ret_native_map
public _pal_ret_native_close
public _pal_ret_native_nul

_pal_ret_native_query proc near
    pushfd
    pushad
    cld
    mov eax,[esp+40]
    mov ecx,[esp+44]
    push 0
    push ecx
    push eax
    int 20h
    dd 00010074h
    add esp,12
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_ret_native_query endp

_pal_ret_native_assign proc near
    pushfd
    pushad
    cld
    push 0
    push 0
    push 1
    push 0d0h
    int 20h
    dd 00010072h
    add esp,16
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_ret_native_assign endp

_pal_ret_native_current proc near
    pushfd
    pushad
    cld
    int 20h
    dd 00010001h
    mov [esp+28],ebx
    popad
    popfd
    ret
_pal_ret_native_current endp

_pal_ret_native_pte proc near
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
_pal_ret_native_pte endp

_pal_ret_native_map proc near
    pushfd
    pushad
    cld
    mov eax,[esp+40]
    mov ecx,[esp+44]
    push 0
    push 0
    push 1
    push 0d0h
    push ecx
    push eax
    int 20h
    dd 0001005dh
    add esp,24
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_ret_native_map endp

_pal_ret_native_close proc near
    pushfd
    pushad
    cld
    mov ebx,[esp+40]
    push 0
    push 7
    push 0
    push -8
    push 1
    push 0d0h
    push ebx
    int 20h
    dd 00010060h
    add esp,28
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_ret_native_close endp

_pal_ret_native_nul proc near
    pushfd
    pushad
    cld
    int 20h
    dd 0001006ah
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_ret_native_nul endp
public _pal_ret_native_reentry
_pal_ret_native_reentry proc near
    pushfd
    pushad
    cld
    int 20h
    dd 00010006h
    mov [esp+28],ecx
    popad
    popfd
    ret
_pal_ret_native_reentry endp
public _pal_ret_native_debug
_pal_ret_native_debug proc near
    pushfd
    pushad
    cld
    int 20h
    dd 000100c1h
    setnz al
    movzx eax,al
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_ret_native_debug endp
_LTEXT ends
end
