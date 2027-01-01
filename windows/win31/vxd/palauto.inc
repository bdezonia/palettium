/* PALPM /AUTO. Offsets relative to the original resident stream slot.
 * Anchor all callback addresses in the same locked LE object. */
.equ COOKIE,8928
.equ TIMER,8932
.equ FIRES,8936
.equ EVENTS,8940
.equ CHANGES,8944
.equ STAGE,8948
.equ SEED,8952
.equ FRAME_PFN,8956
.equ QUEUED,8960
.equ TMP,8964
.equ SCRATCH,8976
.equ STAMP,DATA+8816
.org 1536
/* A VM death or shutdown invalidates even an already queued event.
 * No VMM service or VM dereference on the teardown path. */
auto_control:
    pushfd
    pushad
    cli
    cmp eax,4
    jb ctrl_end
    cmp eax,6
    jbe ctrl_all
    cmp eax,10
    jb ctrl_end
    cmp eax,12
    ja ctrl_end
    call slot_ptr
    cmp [esi+SOURCE],ebx
    jne ctrl_end
    jmp ctrl_clear
ctrl_all:
    call slot_ptr
ctrl_clear:
    mov DWORD PTR [esi+VM],0
    mov DWORD PTR [esi+SOURCE],0
    mov DWORD PTR [esi+TIMER],0
    mov DWORD PTR [esi+QUEUED],0
    mov DWORD PTR [esi+READY],0
ctrl_end:
    popad
    popfd
    clc
    ret

/* V86 control. A fresh complete upload by this VM authorizes one run.
 * DX and SI inputs are the initial checksum, low word first. */
auto_cmd:
    cli
    mov edi,esi
    cmp [edi+SOURCE],ebx
    jne v86_done
    cmp ecx,0xfff0
    je auto_start
    cmp ecx,0xfff1
    je auto_stop
    sub ecx,0xfff2
    cmp ecx,3
    ja v86_done
    mov ax,[edi+FIRES+4*ecx]
    mov [ebp+28],ax
    jmp v86_done
auto_stop:
    cmp [edi+VM],ebx
    jne v86_done
    mov DWORD PTR [edi+VM],0
    mov DWORD PTR [edi+QUEUED],0
    xor esi,esi
    xchg esi,[edi+TIMER]
    test esi,esi
    jz auto_stopped
    push ebp
    int 0x20
    .long 0x1003e
    pop ebp
auto_stopped:
    mov WORD PTR [ebp+28],0x3702
    jmp v86_done
auto_start:
    cmp DWORD PTR [edi+VM],0
    jne v86_done
    cmp DWORD PTR [edi+READY],1
    jne v86_done
    cmp DWORD PTR [edi+COOKIE],-1
    je v86_done
    pushad
    int 0x20
    .long 0x10003
    cmp ebx,[esp+16]
    popad
    je v86_done
    call hash_frame
    cmp ax,[ebp+20]
    jne v86_done
    mov [edi+SEED],eax
    shr eax,16
    cmp ax,[ebp+4]
    jne v86_done
    xor eax,eax
    mov [edi+FIRES],eax
    mov [edi+EVENTS],eax
    mov [edi+CHANGES],eax
    mov [edi+STAGE],eax
    mov [edi+FRAME_PFN],eax
    mov [edi+QUEUED],eax
    inc DWORD PTR [edi+COOKIE]
    mov [edi+VM],ebx
    /* Require a byte-for-byte match while the initial screen is stable. */
    call observe_page
    cmp DWORD PTR [edi+STAGE],0
    jne start_refused
    call schedule
    cmp DWORD PTR [edi+TIMER],0
    je start_refused
    mov WORD PTR [ebp+28],0x3701
    jmp v86_done
start_refused:
    mov DWORD PTR [edi+VM],0
    jmp v86_done

/* EDI = slot. Preserve the V86 caller and all callback registers. */
schedule:
    pushad
    mov ebx,[edi+VM]
    mov edx,[edi+COOKIE]
    mov eax,450
    lea esi,[edi+on_timeout-control+16-SLOT]
    int 0x20
    .long 0x1003d
    mov edi,[esp]
    mov [edi+TIMER],esi
    test esi,esi
    jnz scheduled
    mov DWORD PTR [edi+STAGE],9
scheduled:
    popad
    ret

/* The timeout does no page access. Use the project's priority VM event
 * ABI to run the page check in the guest's own execution context. */
on_timeout:
    pushfd
    pushad
    cli
    cld
    call slot_ptr
    mov edi,esi
    test ebx,ebx
    jz cb_end
    cmp ebx,[edi+VM]
    jne cb_end
    cmp edx,[edi+COOKIE]
    jne cb_end
    cmp DWORD PTR [edi+TIMER],0
    je cb_end
    mov DWORD PTR [edi+TIMER],0
    inc DWORD PTR [edi+FIRES]
    mov DWORD PTR [edi+QUEUED],1
    mov eax,0x10
    mov ecx,0x0b
    lea esi,[edi+on_event-control+16-SLOT]
    int 0x20
    .long 0x10014
cb_end:
    popad
    popfd
    ret
on_event:
    pushfd
    pushad
    cli
    cld
    call slot_ptr
    mov edi,esi
    test ebx,ebx
    jz cb_end
    cmp ebx,[edi+VM]
    jne cb_end
    cmp edx,[edi+COOKIE]
    jne cb_end
    cmp DWORD PTR [edi+QUEUED],1
    jne cb_end
    mov DWORD PTR [edi+QUEUED],0
    inc DWORD PTR [edi+EVENTS]
    call observe_page
    cmp DWORD PTR [edi+STAGE],0
    jne cb_end
    cmp DWORD PTR [edi+EVENTS],120
    jae cb_end
    cmp DWORD PTR [edi+CHANGES],60
    jae cb_end
    call schedule
    jmp cb_end

/* EAX = page number. Reject unavailable or legacy aperture PTEs.
 * _CopyPageTable writes only to locked private storage. */
page_pfn:
    pushad
    mov DWORD PTR [edi+TMP],0
    lea ecx,[edi+TMP]
    push 0
    push ecx
    push 1
    push eax
    int 0x20
    .long 0x10061
    add esp,16
    test eax,eax
    popad
    jz invalid_page
    mov eax,[edi+TMP]
    cmp eax,-1
    je invalid_page
    mov ecx,eax
    test ecx,1
    jz invalid_page
    cmp eax,0xa0000
    jb pfn_ok
    cmp eax,0x100000
    jb invalid_page
pfn_ok:
    and eax,0xfffff000
    clc
    ret
invalid_page:
    stc
    ret

observe_page:
    pushad
    mov DWORD PTR [edi+STAGE],1
    pushad
    int 0x20
    .long 0x10001
    cmp ebx,[esp+16]
    popad
    jne obs_end
    mov edx,[ebx+4]
    test edx,0xfff
    jnz obs_end
    cmp edx,0x100000
    jb obs_end
    cmp edx,0xfff40000
    ja obs_end
    mov DWORD PTR [edi+STAGE],2
    xor eax,eax
    call page_pfn
    jc obs_end
    test DWORD PTR [edi+TMP],4
    jz obs_end
    mov ebp,eax
    mov eax,edx
    shr eax,12
    call page_pfn
    jc obs_end
    cmp eax,ebp
    jne obs_end
    mov DWORD PTR [edi+STAGE],3
    cmp BYTE PTR [edx+0x449],3
    jne obs_end
    cmp WORD PTR [edx+0x44a],80
    jne obs_end
    cmp WORD PTR [edx+0x44e],0
    jne obs_end
    cmp BYTE PTR [edx+0x462],0
    jne obs_end
    cmp WORD PTR [edx+0x484],0x1018
    jne obs_end
    mov DWORD PTR [edi+STAGE],4
    mov eax,0xb8
    call page_pfn
    jc obs_end
    cmp eax,0x100000
    jb obs_end
    test DWORD PTR [edi+TMP],4
    jz obs_end
    mov ebp,eax
    mov DWORD PTR [edi+STAGE],5
    mov eax,edx
    shr eax,12
    add eax,0xb8
    call page_pfn
    jc obs_end
    cmp eax,ebp
    jne obs_end
    mov DWORD PTR [edi+STAGE],6
    cmp DWORD PTR [edi+FRAME_PFN],0
    je copy_text
    cmp [edi+FRAME_PFN],ebp
    jne obs_end
copy_text:
    lea esi,[edx+0xb8000]
    push edi
    lea edi,[edi+SCRATCH]
    mov ecx,1000
    rep movsd
    sub esi,4000
    sub edi,4000
    mov ecx,1000
    repe cmpsd
    pop edi
    jne obs_end
    lea esi,[edi+SCRATCH]
    push edi
    add edi,DATA
    mov ecx,1000
    repe cmpsd
    pop edi
    jne changed_text
    mov [edi+FRAME_PFN],ebp
    jmp obs_ok
changed_text:
    mov DWORD PTR [edi+STAGE],7
    cmp DWORD PTR [edi+FRAME_PFN],0
    je obs_end
    cmp DWORD PTR [edi+TICKET],-1
    je obs_end
    mov DWORD PTR [edi+READY],0
    lea esi,[edi+SCRATCH]
    push edi
    add edi,DATA
    mov ecx,1000
    rep movsd
    pop edi
    or BYTE PTR [edi+DATA+8880],32
    inc DWORD PTR [edi+CHANGES]
    mov WORD PTR [edi+STAMP],0x0524
    mov eax,[edi+CHANGES]
    mov [edi+STAMP+2],al
    mov eax,[edi+SEED]
    lea esi,[edi+STAMP+3]
    call digits
    xor eax,eax
    call digits
    call hash_frame
    lea esi,[edi+STAMP+9]
    call digits
    inc DWORD PTR [edi+TICKET]
    mov DWORD PTR [edi+READY],1
obs_ok:
    mov DWORD PTR [edi+STAGE],0
obs_end:
    popad
    ret

digits:
    mov ecx,6
digit:
    mov edx,eax
    and dl,63
    mov [esi],dl
    inc esi
    shr eax,6
    loop digit
    ret
hash_frame:
    lea esi,[edi+DATA]
    mov ecx,8889
    mov eax,1
hash_byte:
    imul eax,eax,33
    movzx edx,BYTE PTR [esi]
    add eax,edx
    inc esi
    loop hash_byte
    ret
