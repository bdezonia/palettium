; SPDX-License-Identifier: Apache-2.0
; Private system LDT aperture shims. No export to PM clients.
.386p
.model flat
_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public _pal_vdd_os_high_linear
public _pal_vdd_os_build_aperture
public _pal_vdd_os_alloc_aperture
public _pal_vdd_os_get_aperture
public _pal_vdd_os_set_aperture
public _pal_vdd_os_map_a000

; Validated actual VMCB only.
_pal_vdd_os_high_linear proc near
    mov eax,[esp+4]
    mov eax,[eax+4]
    ret
_pal_vdd_os_high_linear endp

; _BuildDescDWORDs(base,FFFFh,12h,0,0)
; automatic protected-mode application DPL, not present, byte limit.
_pal_vdd_os_build_aperture proc near
    pushfd
    pushad
    cld
    mov ebx,[esp+40]
    push 0
    push 0
    push 12h
    push 0ffffh
    push ebx
    int 20h
    dd 0001007ah
    add esp,20
    mov edi,[esp+44]
    mov [edi],eax
    mov [edi+4],edx
    popad
    popfd
    ret
_pal_vdd_os_build_aperture endp

; _Allocate_LDT_Selector(vm,high,low,1,0)
; EDX's LDT metadata deliberately unused.
_pal_vdd_os_alloc_aperture proc near
    pushfd
    pushad
    cld
    mov ebx,[esp+40]
    mov esi,[esp+44]
    push 0
    push 1
    push dword ptr [esi]
    push dword ptr [esi+4]
    push ebx
    int 20h
    dd 00010078h
    add esp,20
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_vdd_os_alloc_aperture endp

; _GetDescriptor(sel,vm,0) returns low EAX, high EDX.
_pal_vdd_os_get_aperture proc near
    pushfd
    pushad
    cld
    mov ebx,[esp+40]
    mov esi,[esp+44]
    push 0
    push ebx
    push esi
    int 20h
    dd 0001007bh
    add esp,12
    mov edi,[esp+48]
    mov [edi],eax
    mov [edi+4],edx
    popad
    popfd
    ret
_pal_vdd_os_get_aperture endp

; _SetDescriptor(sel,vm,high,low,0) returns nonzero on success.
_pal_vdd_os_set_aperture proc near
    pushfd
    pushad
    cld
    mov ebx,[esp+40]
    mov esi,[esp+44]
    mov edi,[esp+48]
    push 0
    push dword ptr [edi]
    push dword ptr [edi+4]
    push ebx
    push esi
    int 20h
    dd 0001007ch
    add esp,20
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_vdd_os_set_aperture endp
; _PhysIntoV86(physical page A0h,vm,linear page A0h,16,0).
; No caller-selected physical/linear range; no B000/B800 grant.
_pal_vdd_os_map_a000 proc near
    pushfd
    pushad
    cld
    mov ebx,[esp+40]
    push 0
    push 16
    push 0a0h
    push ebx
    push 0a0h
    int 20h
    dd 0001005eh
    add esp,20
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_vdd_os_map_a000 endp
_LTEXT ends
end
