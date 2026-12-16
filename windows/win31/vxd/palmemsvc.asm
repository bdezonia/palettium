; SPDX-License-Identifier: Apache-2.0
; Windows 3.1 ONLY: _PageAllocate returns EAX=handle, EDX=linear.
; Native routines called with Watcom -ecc (cdecl stack arguments).
.386p
.model flat
_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public _pal_mem_native_allocate
public _pal_mem_native_info
public _pal_mem_native_free

_pal_mem_native_allocate proc near
    pushfd
    pushad
    cld
    mov eax,[esp+44]         ; pages (cookie ignored)
    push 9                   ; PageFixed | PageZeroInit
    push 0                   ; physical address output unused
    push 0                   ; maxPhys unused
    push 0                   ; minPhys unused
    push 0                   ; alignMask unused
    push 0                   ; no VM handle for PG_SYS
    push 1                   ; PG_SYS
    push eax                 ; nPages
    int 20h
    dd 00010053h             ; _PageAllocate
    add esp,32
    ; Keep both outputs distinct, even if a nonzero handle has no address.
    mov ecx,[esp+48]
    mov [ecx],edx
    mov [esp+28],eax         ; saved EAX becomes C return value
    popad
    popfd
    ret
_pal_mem_native_allocate endp

_pal_mem_native_info proc near
    pushfd
    pushad
    cld
    mov eax,[esp+44]         ; hMem
    push 0
    push eax
    int 20h
    dd 00010058h             ; _PageGetSizeAddr: EAX=pages, EDX=linear
    add esp,8
    mov ecx,[esp+48]
    mov [ecx],edx
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_mem_native_info endp

_pal_mem_native_free proc near
    pushfd
    pushad
    cld
    mov eax,[esp+44]         ; hMem, never linear address
    push 0
    push eax
    int 20h
    dd 00010055h             ; _PageFree: nonzero=success
    add esp,8
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_mem_native_free endp
_LTEXT ends
end
