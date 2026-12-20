; Game station rules for the alternate Custom station. The two priority
; loops in 01.003.001 keep the station in r15. Retuning still uses r12.
BITS 64
DEFAULT REL
%define START 0xE802000
%define STATION 0xE6E2000
%define COUNTS 0xE6E2F30
%define R(x) ($$ + ((x) - START))
ORG START

retune:
    mov r12, [rbp-0x10b8]
    push rax
    lea rax, [R(STATION)]
    cmp r12, rax
    pop rax
    jne .regular
    inc dword [R(COUNTS)]
    mov r15b, [rbp-0x1069]
    jmp 0x118541E
.regular:
    jmp 0x1185395

; Both paths next test the listener priority in ebx.
%macro priority 3
    times %1 - ($-$$) db 0
    mov r15, [rbp-0x2a0]
    push rax
    lea rax, [R(STATION)]
    cmp r15, rax
    pop rax
    jne %%regular
    xor ebx, ebx
    inc dword [R(COUNTS + %2)]
%%regular:
    jmp %3
%endmacro
priority 0xb0, 4, 0x5466F5
priority 0xe0, 8, 0x547690

times 0x120 - ($-$$) db 0
random_pick:
    push r8
    push r9
    movsxd r8, dword [rcx+0x964]
    cmp r8d, 2
    jl .regular
    lea r9, [R(STATION)]
    cmp [rcx+r8*8+0x38], r9
    jne .regular
    dec r8d
    idiv r8d
    inc dword [R(COUNTS + 12)]
    pop r9
    pop r8
    jmp 0x69F31C8
.regular:
    pop r9
    pop r8
    idiv dword [rcx+0x964]
    jmp 0x69F31C8

times 0x170 - ($-$$) db 0
track_name:
    lea rax, [R(STATION)]
    cmp rdi, rax
    jne .regular
    inc dword [R(COUNTS + 16)]
    xor eax, eax
    ret
.regular:
    push rbp
    mov rbp, rsp
    push r14
    push rbx
    jmp 0xF9C0B7

times 0x200 - ($-$$) db 0
next_station:
    mov rax, [rdi+rdx*8+0x40]
    lea r11, [R(STATION)]
    cmp rax, r11
    je .skip
    mov rdx, [rax+0x368]
    jmp 0x1185B91
.skip:
    inc dword [R(COUNTS + 32)]
    jmp 0x1185BB1
