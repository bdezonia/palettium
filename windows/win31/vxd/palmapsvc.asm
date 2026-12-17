; SPDX-License-Identifier: Apache-2.0
; Windows 3.1, isolated reserved non-video V86 mapping only.
.386p
.model flat
_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public _pal_map_native_reserve
public _pal_map_native_nul
public _pal_map_native_map
public _pal_map_native_pte

_pal_map_native_reserve proc near
    pushfd
    pushad
    cld
    push 408h                  ; GVDAPageAlign | GVDAReclaim
    push 1000h                 ; one page, initialization only
    int 20h
    dd 000100a8h               ; _Allocate_Global_V86_Data_Area
    add esp,8
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_map_native_reserve endp

_pal_map_native_nul proc near
    pushfd
    pushad
    cld
    int 20h
    dd 0001006ah               ; _GetNulPageHandle
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_map_native_nul endp

_pal_map_native_map proc near
    pushfd
    pushad
    cld
    mov eax,[esp+40]           ; hMem
    mov ecx,[esp+44]           ; hVM
    mov edx,[esp+48]           ; V86 page number
    push 0                     ; flags
    push 0                     ; page offset in block
    push 1                     ; page count
    push edx
    push ecx
    push eax
    int 20h
    dd 0001005dh               ; _MapIntoV86
    add esp,24
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_map_native_map endp

; vm=0 is a system linear address. Other VM handles obtained exclusively
; via real control notifications. Documented VM CB_High_Linear offset +4.
_pal_map_native_pte proc near
    pushfd
    pushad
    cld
    mov ebx,[esp+40]
    mov eax,[esp+44]
    test ebx,ebx
    jz short pte_addr
    add eax,[ebx+4]
    jc short pte_bad
pte_addr:
    shr eax,12
    mov ecx,[esp+48]
    push 0
    push ecx                  ; caller-private DWORD buffer
    push 1
    push eax
    int 20h
    dd 00010061h              ; _CopyPageTable
    add esp,16
    jmp short pte_done
pte_bad:
    xor eax,eax
pte_done:
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_map_native_pte endp
_LTEXT ends
end
