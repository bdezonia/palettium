; SPDX-License-Identifier: Apache-2.0
; Selected resident VDD only. No client-mode export, no VM mapping.
.386p
.model flat
_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public _pal_vdd_os_map_resident_a000
public _pal_vdd_os_map_resident_b800
public _pal_vdd_os_in8
public _pal_vdd_os_out8
public _pal_vdd_os_out16
public _pal_vdd_os_read8s
public _pal_vdd_os_write8s
public _pal_vdd_os_map_owner_page

; _MapPhysToLinear(A0000h,10000h,0) -> ring-0 DS offset.
; Device_Init once, stable throughout session; never exported to PM.
_pal_vdd_os_map_resident_a000 proc near
    pushfd
    pushad
    cld
    push 0
    push 10000h
    push 0a0000h
    int 20h
    dd 0001006ch
    add esp,12
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_vdd_os_map_resident_a000 endp

; Optional ring-0 B800 text transport, never mapped into a client.
_pal_vdd_os_map_resident_b800 proc near
    pushfd
    pushad
    cld
    push 0
    push 8000h
    push 0b8000h
    int 20h
    dd 0001006ch
    add esp,12
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_vdd_os_map_resident_b800 endp

; C validates exact selected device port inventory before calling.
_pal_vdd_os_in8 proc near
    pushfd
    push edx
    mov edx,[esp+12]
    xor eax,eax
    in al,dx
    pop edx
    popfd
    ret
_pal_vdd_os_in8 endp
_pal_vdd_os_out8 proc near
    push eax
    push edx
    mov edx,[esp+12]
    mov eax,[esp+16]
    out dx,al
    pop edx
    pop eax
    ret
_pal_vdd_os_out8 endp
; Native indexed word OUT, not two separately dispatched traps.
_pal_vdd_os_out16 proc near
    push eax
    push edx
    mov edx,[esp+12]
    mov eax,[esp+16]
    out dx,ax
    pop edx
    pop eax
    ret
_pal_vdd_os_out16 endp

; Each transfer is an exact range of bytes, C-validated, no implicit
; aperture read on a write. Both source and destination are ring-0
; flat DS offsets; set ES=DS for the string operation, restore ES.
_pal_vdd_os_read8s proc near
    pushfd
    pushad
    mov esi,[esp+40]
    mov edi,[esp+44]
    mov ecx,[esp+48]
    push es
    push ds
    pop es
    cld
    rep movsb
    pop es
    popad
    popfd
    ret
_pal_vdd_os_read8s endp
_pal_vdd_os_write8s proc near
    pushfd
    pushad
    mov edi,[esp+40]
    mov esi,[esp+44]
    mov ecx,[esp+48]
    push es
    push ds
    pop es
    cld
    rep movsb
    pop es
    popad
    popfd
    ret
_pal_vdd_os_write8s endp
; _PhysIntoV86(page,vm,page,1,0): same physical and virtual page,
; one page only, with native argument bounds as defense in depth.
_pal_vdd_os_map_owner_page proc near
    pushfd
    pushad
    cld
    mov ebx,[esp+40]
    mov edx,[esp+44]
    xor eax,eax
    test ebx,ebx
    jz short map_done
    cmp edx,0a0h
    jb short map_done
    cmp edx,0bfh
    ja short map_done
    push 0
    push 1
    push edx
    push ebx
    push edx
    int 20h
    dd 0001005eh
    add esp,20
map_done:
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_vdd_os_map_owner_page endp
_LTEXT ends
end
