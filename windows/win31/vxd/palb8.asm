; SPDX-License-Identifier: Apache-2.0
; Same PALRET VMM service ABI, fixed to one B800 text page.
.386p
.model flat
_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public _pal_b8_map
public _pal_b8_close
public _pal_b8_nul
_pal_b8_map proc near
    pushfd
    pushad
    cld
    mov eax,[esp+40]
    mov ecx,[esp+44]
    push 0
    push 0
    push 1
    push 0b8h
    push ecx
    push eax
    int 20h
    dd 0001005dh
    add esp,24
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_b8_map endp

_pal_b8_close proc near
    pushfd
    pushad
    cld
    mov ebx,[esp+40]
    push 0
    push 7
    push 0
    push -8
    push 1
    push 0b8h
    push ebx
    int 20h
    dd 00010060h
    add esp,28
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_b8_close endp

_pal_b8_nul proc near
    pushfd
    pushad
    cld
    int 20h
    dd 0001006ah
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_b8_nul endp
_LTEXT ends
end
