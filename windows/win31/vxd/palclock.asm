; SPDX-License-Identifier: Apache-2.0
; Private guest lab only. Win386 VMM Get_Last_Updated_System_Time
; is an asynchronous service. Preserve flags and all GPRs except EAX.
.386p
.model flat
_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public _pal_guest_system_ms
_pal_guest_system_ms proc near
    pushfd
    pushad
    cld
    int 20h
    dd 000100cfh
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_guest_system_ms endp
_LTEXT ends
end
