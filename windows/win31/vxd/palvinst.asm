; SPDX-License-Identifier: Apache-2.0
; Win3.1 registration at Device_Init only. The VMM links the caller's resident record.
.386p
.model flat
_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public _pal_vdd_add_instance
_pal_vdd_add_instance proc near
    pushfd
    pushad
    cld
    mov eax,[esp+40]          ; cdecl first argument
    push 0                    ; flags
    push eax                  ; instance record
    int 20h
    dd 000100a6h              ; _AddInstanceItem
    add esp,8
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_vdd_add_instance endp
; VM_Critical_Init only, after checking the current guest and aliases.
public _pal_vdd_instance_byte
_pal_vdd_instance_byte proc near
    mov eax,[esp+4]
    mov edx,[esp+8]
    mov [eax],dl
    ret
_pal_vdd_instance_byte endp
_LTEXT ends
end
