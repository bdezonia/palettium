; SPDX-License-Identifier: Apache-2.0
; Observe descriptor in actual Win16 protected-mode context.
; No load of target selector, no memory reference through target,
; no DPMI/Windows/VMM call. LAR/LSL do not guarantee presence:
; use explicit access byte and both VERR/VERW as additional checks.
.386
PALPS_CODE segment word public use16 'CODE'
assume cs:PALPS_CODE
public _pal_pm_observe16
_pal_pm_observe16 proc far
    push bp
    mov bp,sp
    pushfd
    pushad
    push es
    les di,[bp+8]              ; only caller's local result buffer
    mov bx,[bp+6]              ; candidate selector (never loaded)
    xor cx,cx
    xor eax,eax
    lar eax,bx
    jnz short no_lar
    or cx,1
    jmp short got_lar
no_lar:
    xor eax,eax
got_lar:
    mov es:[di+4],eax
    xor eax,eax
    lsl eax,bx
    jnz short no_lsl
    or cx,2
    jmp short got_lsl
no_lsl:
    xor eax,eax
got_lsl:
    mov es:[di+8],eax
    verr bx
    jnz short no_read
    or cx,4
no_read:
    verw bx
    jnz short no_write
    or cx,8
no_write:
    mov es:[di],cx
    mov ax,cs
    and ax,3
    mov es:[di+2],ax
    pop es
    popad
    popfd
    pop bp
    retf
_pal_pm_observe16 endp
PALPS_CODE ends
end
