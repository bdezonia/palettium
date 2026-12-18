; SPDX-License-Identifier: Apache-2.0
; Compile-only Win386 scheduler observation and hooked V86 closure.
; No task suspension, priority changes, critical claim, or enabling
; of raw mapping/untrapped ports. No arbitrary page ranges.
.386p
.model flat
_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public _pal_vdd_sched_current
public _pal_vdd_sched_reentry
public _pal_vdd_sched_next
public _pal_vdd_sched_critical
public _pal_vdd_os_close_v86
public _pal_vdd_os_v86_ptes
public _pal_vdd_os_trap_local
public _pal_vdd_os_client_pte

_pal_vdd_sched_current proc near
    pushfd
    pushad
    cld
    int 20h
    dd 00010001h
    mov [esp+28],ebx
    popad
    popfd
    ret
_pal_vdd_sched_current endp

_pal_vdd_sched_reentry proc near
    pushfd
    pushad
    cld
    int 20h
    dd 00010006h
    mov [esp+28],ecx
    popad
    popfd
    ret
_pal_vdd_sched_reentry endp

_pal_vdd_sched_next proc near
    pushfd
    pushad
    cld
    mov ebx,[esp+40]
    int 20h
    dd 0001003bh
    mov [esp+28],ebx
    popad
    popfd
    ret
_pal_vdd_sched_next endp

; Get_Crit_Status_No_Block, NOT Get_Crit_Section_Status. CF is
; priority boost observation, not success and not an exclusion lock.
_pal_vdd_sched_critical proc near
    pushfd
    pushad
    cld
    int 20h
    dd 000100f1h
    setc al
    movzx eax,al
    mov edi,[esp+40]
    mov [edi],ebx
    mov [edi+4],ecx
    mov [edi+8],eax
    popad
    popfd
    ret
_pal_vdd_sched_critical endp

; _ModifyPageBits(vm,A0h,32,~7,0,PG_HOOKED=7,flags=0).
; Always clears access/dirty bits too. No physical frame assignment.
_pal_vdd_os_close_v86 proc near
    pushfd
    pushad
    cld
    mov ebx,[esp+40]
    push 0
    push 7
    push 0
    push -8
    push 32
    push 0a0h
    push ebx
    int 20h
    dd 00010060h
    add esp,28
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_vdd_os_close_v86 endp

; _CopyPageTable of exact VGA range, 32 DWORD private buffer.
; vm=0 low alias of current VM; otherwise use actual VMCB+4
; CB_High_Linear. Require aligned >=1MiB and no 32-bit range wrap.
_pal_vdd_os_v86_ptes proc near
    pushfd
    pushad
    cld
    mov ebx,[esp+40]
    mov ecx,[esp+44]
    xor eax,eax
    test ebx,ebx
    jz short fence_pte_base
    mov eax,[ebx+4]
    test eax,0fffh
    jnz short fence_pte_bad
    cmp eax,100000h
    jb short fence_pte_bad
    cmp eax,0fff40000h
    ja short fence_pte_bad
fence_pte_base:
    shr eax,12
    add eax,0a0h
    push 0
    push ecx
    push 32
    push eax
    int 20h
    dd 00010061h
    add esp,16
    jmp short fence_pte_done
fence_pte_bad:
    xor eax,eax
fence_pte_done:
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_vdd_os_v86_ptes endp

_pal_vdd_os_trap_local proc near
    pushfd
    pushad
    cld
    mov ebx,[esp+40]
    mov edx,[esp+44]
    int 20h
    dd 00010098h
    popad
    popfd
    ret
_pal_vdd_os_trap_local endp
; Actual selected VDD's guarded client witness, one PTE only.
; Same _CopyPageTable ABI as PALRET; no diagnostic address or mapping.
_pal_vdd_os_client_pte proc near
    pushfd
    pushad
    cld
    mov eax,[esp+40]
    shr eax,12
    mov ecx,[esp+44]
    push 0
    push ecx
    push 1
    push eax
    int 20h
    dd 00010061h
    add esp,16
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_vdd_os_client_pte endp
_LTEXT ends
end
