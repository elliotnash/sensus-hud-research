@ OpenIHU SDK - ARM-mode process entry point.
@ The CE7 kernel starts a process's main thread in ARM state at the PE entry
@ address, so the entry must be ARM code (every MSVC-built CE binary has an
@ even, ARM-mode entry). clang's Windows target only assembles Thumb, so the
@ ARM instructions are emitted as words. The stub calls our Thumb C entry.
    .syntax unified
    .text
    .globl ihu_arm_entry
    .p2align 2
ihu_arm_entry:
    @ ihu-dump local patch: CE7 can start the main thread with SP only 4-byte
    @ aligned (seen in QEMU when started by CreateProcess with a command line).
    @ AAPCS code assumes 8: 64-bit va_arg then reads the wrong slots. Align it,
    @ keeping the first word push {r4,lr} that ihu-cefix.py looks for.
    .word 0xE92D4010        @ push {r4, lr}
    .word 0xE1A0400D        @ mov  r4, sp
    .word 0xE3CDD007        @ bic  sp, sp, #7
    .word 0xE59FC00C        @ ldr  r12, [pc, #12]  -> the word below
    .word 0xE38CC001        @ orr  r12, r12, #1    (Thumb bit)
    .word 0xE12FFF3C        @ blx  r12
    .word 0xE1A0D004        @ mov  sp, r4
    .word 0xE8BD8010        @ pop  {r4, pc}
    .word WinMainCRTStartup
