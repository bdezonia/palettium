; SPDX-License-Identifier: Apache-2.0
; Win16 16:16 exchange. Zero selects the original local test.
; Nonzero is reserved for the preflighted standalone PALPM lab.
.386
PALGRPM_CODE segment word public use16 'CODE'
assume cs:PALGRPM_CODE
extrn _pal_grab_simulate:far
public _pal_grab_loop

; unsigned far cdecl pal_grab_loop(PAL_GrabRegs far *packet, unsigned long target)
_pal_grab_loop proc far
    push bp
    mov bp,sp
    pushfd
    pushad
    push ds
    push es
    push fs
    push gs
    ; BP-8 is saved EAX. BP-48 is a private 16:16 call target.
    sub sp,4
    mov eax,[bp+10]
    mov [bp-48],eax
    test eax,eax
    jnz short target_ready
    mov word ptr [bp-48],offset local_receiver
    mov word ptr [bp-46],cs
target_ready:
    cld
    les si,dword ptr [bp+6]
    mov eax,es:[si]
    mov ebx,es:[si+4]
    mov ecx,es:[si+8]
    mov edx,es:[si+12]
    mov edi,es:[si+20]
    mov esi,es:[si+16]
    call dword ptr [bp-48]
    jc short refused
    ; Publish only on carry clear. Reload the packet after the call.
    push edi
    les di,dword ptr [bp+6]
    mov es:[di],eax
    mov es:[di+4],ebx
    mov es:[di+8],ecx
    mov es:[di+12],edx
    mov es:[di+16],esi
    pop dword ptr es:[di+20]
    mov word ptr [bp-8],1
    jmp short restore
refused:
    mov word ptr [bp-8],0
restore:
    add sp,4
    pop gs
    pop fs
    pop es
    pop ds
    popad
    popfd
    pop bp
    retf
_pal_grab_loop endp

; Build an independent request on SS, then return the six response
; registers and CF. No Win16 API calls while this stack record is live.
local_receiver proc far
    push bp
    mov bp,sp
    push edi
    push esi
    push edx
    push ecx
    push ebx
    push eax
    mov ax,sp
    push ss
    push ax
    call _pal_grab_simulate
    add sp,4
    test ax,ax
    jz short reject_packet
    pop eax
    pop ebx
    pop ecx
    pop edx
    pop esi
    pop edi
    pop bp
    clc
    retf
reject_packet:
    mov sp,bp
    pop bp
    stc
    retf
local_receiver endp
PALGRPM_CODE ends
end
