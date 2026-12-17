#!/bin/bash
# icon.c -> icon.bin at 0x8F6AE70 (one-shot image + texture helper thread, RADIO-INJECT.md sec. 7) -> ../ri_iconhook.h
set -e
cd "$(dirname "$0")"
gcc -Os -ffreestanding -fpie -fvisibility=hidden -mno-red-zone -fno-asynchronous-unwind-tables -fno-stack-protector \
    -fno-builtin -fno-math-errno -fno-jump-tables -fno-tree-vectorize -mno-avx -fcf-protection=none -c icon.c -o icon.o
ld -T icon.ld -o icon.elf icon.o
objcopy -O binary -j .text icon.elf icon.bin
python3 -c "b=open('icon.bin','rb').read(); open('../ri_iconhook.h','w').write('/* icon hook (radioinject/icon.c, build_icon.sh): %d B at RVA 0x8F6AE70 (hook + texture helper thread) */\n#define RI_ICONHOOK_LEN %d\nstatic const char RI_ICONHOOK_HEX[] = \"%s\";\n' % (len(b), len(b), b.hex()))"
