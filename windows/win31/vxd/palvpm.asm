; SPDX-License-Identifier: Apache-2.0
; Private PM subdispatcher ONLY, not DDB PM API entry. The eventual
; actual PM dispatcher calls this with native EBX=VM, EBP=VMM CRS.
; CF=0 consumed, CF=1 unrecognized (forward standard public API).
; CF is native dispatcher status, not client EFLAGS. No V86 route.
.386p
.model flat
extrn _pal_vdd_pm_reply_native:near
_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public PAL_VDD_PM_PRIVATE
PAL_VDD_PM_PRIVATE proc near
    pushfd
    pushad
    cld
    push ebp
    push ebx
    call _pal_vdd_pm_reply_native
    add esp,8
    test eax,eax
    jz short pm_chain
    cmp eax,1
    jne short pm_fatal
    popad
    popfd
    clc
    ret
pm_chain:
    popad
    popfd
    stc
    ret
pm_fatal:
    popad
    popfd
    cld
    xor eax,eax
    xor esi,esi
pm_stop:
    int 20h
    dd 000100beh
    jmp short pm_stop
PAL_VDD_PM_PRIVATE endp
_LTEXT ends
end
