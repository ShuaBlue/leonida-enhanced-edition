; GTA VI 01.003.001. Request 120 Hz on each screen open.
; IsOutputSupported / ConfigureOutput mode 15 from illusionyy / PS Patch System (Apache-2.0).
; Open-slot approach and flip-rate constants from HSgod.
; Entered via the PLT `jmp [GOT]`: rsp = 8 mod 16, the game's arguments untouched.
BITS 64
%ifndef CAVE
%define CAVE 0x8ECA400
%endif
ORG CAVE
%define B(a) [rel $$ + ((a) - CAVE)]
%define REAL 0xE6E3E80   ; u64 real sceVideoOutOpen
%define ISP  0xE6E3E88   ; u64 sceVideoOutIsOutputSupported
%define CFG  0xE6E3E90   ; u64 sceVideoOutConfigureOutput
%define STAT 0xE6E3E98   ; u32 0 pending, 1 = 120 Hz on, 2 = not supported / failed
%define R1   0xE6E3E9C   ; u32 IsOutputSupported result
%define R2   0xE6E3EA0   ; u32 ConfigureOutput result
%define HND  0xE6E3EA4   ; u32 handle returned by Open
%define NOPEN 0xE6E3EA8  ; u32 sceVideoOutOpen calls seen

open_entry:                  ; CAVE + 0
    push rbx                 ; rsp = 0 mod 16
    call qword B(REAL)       ; the real sceVideoOutOpen with the game's arguments
    mov ebx, eax
    mov B(HND), eax
    lock inc dword B(NOPEN)
    test eax, eax
    js .ret                  ; Open failed: leave it alone
                             ; v5: every screen open asks for 120 Hz (like HSgod's wrapper), no late call needed
    mov rax, B(ISP)
    test rax, rax
    jz .fail
    mov edi, ebx
    mov esi, 15
    xor edx, edx
    xor ecx, ecx
    xor r8d, r8d
    call rax
    mov B(R1), eax
    test eax, eax
    jle .fail
    mov rax, B(CFG)
    test rax, rax
    jz .fail
    mov edi, ebx
    mov esi, 15
    xor edx, edx
    xor ecx, ecx
    xor r8d, r8d
    call rax
    mov B(R2), eax
    test eax, eax
    jnz .fail
    mov dword B(STAT), 1
    jmp .ret
.fail:
    cmp dword B(STAT), 0
    jne .ret                 ; an earlier open already got 120 Hz: keep that result
    mov dword B(STAT), 2
.ret:
    mov eax, ebx
    pop rbx
    ret
