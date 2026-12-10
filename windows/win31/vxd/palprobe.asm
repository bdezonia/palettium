; SPDX-License-Identifier: Apache-2.0
; Palettium static Win3.1 VxD loader probe. Not a display device.
.386p
.model flat

extrn _pal_probe_control:near

_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public PAL_CONTROL
PAL_CONTROL proc near
    ; VMM notification in EAX. Preserve all registers and original flags
    ; other than carry (the documented success/failure result).
    pushfd
    pushad
    cld
    push eax
    call _pal_probe_control
    add esp,4
    test eax,eax
    jnz probe_failed
    popad
    popfd
    clc
    ret
probe_failed:
    popad
    popfd
    stc
    ret
PAL_CONTROL endp
_LTEXT ends

_LDATA segment dword public use32 'DATA'
public PAL_DDB
PAL_DDB label byte
    dd 0                         ; VMM next link
    dw 030ah                     ; Win3.1 SDK ABI
    dw 0                         ; no assigned device ID
    db 1,0                       ; probe version 1.00
    dw 0                         ; VMM flags
    db 'PALPROBE'                ; exactly eight bytes
    dd 07fffffffh                ; chosen late initialization order
    dd offset flat:PAL_CONTROL   ; loader-relocated linear address
    dd 0                         ; V86 API
    dd 0                         ; PM API
    dd 0                         ; V86 API CS:IP
    dd 0                         ; PM API CS:IP
    dd 0                         ; reference data
    dd 0                         ; service table pointer
    dd 0                         ; service count
_LDATA ends
end
