; SPDX-License-Identifier: Apache-2.0
; Read-only Win3.1 system VM service probe. No video ownership.
.386p
.model flat
extrn _pal_sys_check:near

_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public PAL_CONTROL
PAL_CONTROL proc near
    pushfd
    pushad
    cld
    cmp eax,1                  ; Device_Init ONLY
    jne short sys_ok
    push ebx                   ; original notification handle (second arg)
    int 20h
    dd 00010003h               ; VMM:Get_Sys_VM_Handle, result in EBX
    push ebx                   ; service result (first arg)
    cld
    call _pal_sys_check
    add esp,8
    test eax,eax
    jnz short sys_failed
sys_ok:
    popad
    popfd
    clc
    ret
sys_failed:
    popad
    popfd
    stc
    ret
PAL_CONTROL endp
_LTEXT ends

_LDATA segment dword public use32 'DATA'
public PAL_DDB
PAL_DDB label byte
    dd 0
    dw 030ah
    dw 0
    db 1,0
    dw 0
    db 'PALSYSVM'
    dd 07fffffffh
    dd offset flat:PAL_CONTROL
    dd 0,0,0,0,0,0,0
_LDATA ends
end
