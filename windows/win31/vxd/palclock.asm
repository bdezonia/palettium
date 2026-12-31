; SPDX-License-Identifier: Apache-2.0
; Shared by the isolated PALRET probe and private guest lab. Win386 VMM Get_Last_Updated_System_Time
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
; Test_Debug_Installed. ZF set means no VMM debugger.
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
