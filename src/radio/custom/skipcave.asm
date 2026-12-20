; VI-Patch Custom silent (auto v3, 2026-12-01): skip the per-station update for the Custom clone.
; Site 0x65B7F6A in the station loop (for every obj+0x40 entry): `mov rdi, r15 ; call 0x545860` (8 bytes,
; orig 4c 89 ff e8 ee d8 f8 f9), back to 0x65B7F72. rax/rdi are clobbered by the call anyway (next instruction
; reloads rax). While ON != 0 and the station is the clone (eboot bss 0xE6E2000), the update is not called:
; the clone builds / feeds no streams. Cave 0x8ECB780. No data in the cave.
BITS 64
%ifndef CAVE
%define CAVE 0x8ECB780
%endif
ORG CAVE
%define B(a) [rel $$ + ((a) - CAVE)]
%define CLONE 0xE6E2000
%define ON    0xE6E2F20   ; u32 1 = skip the clone's update
%define HITS  0xE6E2F24   ; u32 skipped updates
%define UPD   0x545860
%define BACK  0x65B7F72

entry:
    mov rdi, r15
    cmp dword B(ON), 0
    je .call
    lea rax, B(CLONE)
    cmp rdi, rax
    jne .call
    inc dword B(HITS)
    jmp BACK
.call:
    call UPD
    jmp BACK
