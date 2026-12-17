; SPDX-License-Identifier: Apache-2.0
; Win16 large-model cdecl far call. Caller supplies previously
; qualified PM endpoint as offset, selector WORDs and local far
; PAL_PmWords pointer. No global scratch, no VDD lookup or fallback.
.386
PALPM_CODE segment word public use16 'CODE'
assume cs:PALPM_CODE
public _pal_pm_call16
_pal_pm_call16 proc far
    push bp
    mov bp,sp
    pushfd
    pushad
    push ds
    push es
    push fs
    push gs
    cld
    ; Marshal low words, zero their high halves, preserve original ES.
    push es
    les di,[bp+10]
    movzx eax,word ptr es:[di]
    movzx ebx,word ptr es:[di+2]
    movzx ecx,word ptr es:[di+4]
    movzx edx,word ptr es:[di+6]
    movzx esi,word ptr es:[di+8]
    movzx edi,word ptr es:[di+10]
    pop es
    push bp
    call dword ptr [bp+6]
    pop bp
    ; Preserve returned DI while reloading the local buffer pointer.
    push di
    les di,[bp+10]
    mov es:[di],ax
    mov es:[di+2],bx
    mov es:[di+4],cx
    mov es:[di+6],dx
    mov es:[di+8],si
    pop ax
    mov es:[di+10],ax
    pop gs
    pop fs
    pop es
    pop ds
    popad
    popfd
    pop bp
    retf
_pal_pm_call16 endp
PALPM_CODE ends
end
