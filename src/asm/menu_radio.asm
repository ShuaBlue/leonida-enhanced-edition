; Menu Music row, Radio (own memory block 0xE824000): the radio the player had on plays on in the pause menu and on the
; map. The game pauses radio tracks (audio timer 2) and radio emitters (timer 3) there; with these three hooks it does
; not, but only while the player's own radio plays. With the radio off everything pauses as in the game.
;
; HEARD: set to HOLD each time the radio update sees the player's emitter playing with a level above 0 (read before the
; menu fade), counted down once per audio update: 0 a few frames after the radio went off. The game's own state for this
; (radio +0xF90) cannot be used: it is 0 in the menu.
; MENU: 1 if the game's last timer 3 test saw a pause menu or the map open.
; Both are only written here (vipatch.c mm_set zeroes them before the hooks go in).
BITS 64
%define CAVE  0xE824000
%define HEARD 0xE824100
%define MENU  0xE824101
%define HOLD  8
ORG CAVE
%define R(a) [rel $$ + ((a) - CAVE)]

; Radio update, 0x65B857E (9 B, vmulss xmm1, xmm0, [r15+0xFD4]): level of the player's playing emitter in xmm0, times
; the frontend fade. Not counted while a script has the flag FrontendRadioDisabled (counter 0xD66BBB8) set: the radio is
; then only a sound in the world. eax and the flags are free: the game loads rax and tests it next.
    vmulss xmm1, xmm0, [r15 + 0xFD4]
    vmovd eax, xmm0
    test eax, eax
    jle .silent                   ; 0 or negative
    cmp dword R(0xD66BBB8), 0
    jg .silent
    mov byte R(HEARD), HOLD
.silent:
    jmp 0x65B8587

; Timer 3 test 0x1899620, at 0x18998BF (7 B, cmp byte [0xE6B5E20], 0). bl bit 0: a pause menu is open, r11b: the map
; is. eax is free (al is loaded next), ecx is not.
    times 0x40 - ($ - $$) int3
    mov eax, ebx
    or eax, r11d
    and al, 1
    mov byte R(MENU), al
    jz .game
    cmp byte R(HEARD), 0
    jne 0x18998E8                 ; as with no menu open: only the last test (photo mode) is left
.game:
    cmp byte R(0xE6B5E20), 0
    jmp 0x18998C6                 ; its jne takes these flags

; Audio update, 0x6596E50 (5 B, mov esi, 1): esi is the paused state timer 2 gets if one of the two pause bytes the
; menu can set is set. The game calls functions right before this, so the volatile registers are free and the stack is
; aligned. 0xE3A8A0 (a pause menu is open) is called by this function itself further down; the map comes from MENU.
    times 0x80 - ($ - $$) int3
    cmp byte R(HEARD), 0
    je .paused
    dec byte R(HEARD)
    call 0xE3A8A0
    or al, R(MENU)
    jz .paused
    mov rax, R(0xD61BA08)
    cmp dword [rax], 2            ; photo mode: timer 3 pauses, so this one too
    je .paused
    movzx esi, byte R(0xE6B5E21)  ; what the game uses when neither byte is set: this one always pauses
    jmp 0x6596E55
.paused:
    mov esi, 1
    jmp 0x6596E55
