.intel_syntax noprefix

.section .text.start,"ax",@progbits
.global _start
.type _start, @function

_start:
    mov eax, DWORD PTR [esp + 4]
    push OFFSET FLAT:.Lhello
    call DWORD PTR [eax + 4]
    add esp, 4
    ret
.size _start, .-_start

.section .rodata,"a",@progbits
.Lhello:
    .asciz "Hello from KIX x86 Assembly!"
