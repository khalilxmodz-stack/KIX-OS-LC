.section .text
.code32
.global kix_setjmp
.type kix_setjmp,@function
kix_setjmp:
    mov 4(%esp), %edx
    mov %ebx, 0(%edx)
    mov %esi, 4(%edx)
    mov %edi, 8(%edx)
    mov %ebp, 12(%edx)
    lea 4(%esp), %ecx
    mov %ecx, 16(%edx)
    mov (%esp), %ecx
    mov %ecx, 20(%edx)
    xor %eax, %eax
    ret

.global kix_longjmp
.type kix_longjmp,@function
kix_longjmp:
    mov 4(%esp), %edx
    mov 8(%esp), %eax
    test %eax, %eax
    jnz 1f
    mov $1, %eax
1:
    mov 0(%edx), %ebx
    mov 4(%edx), %esi
    mov 8(%edx), %edi
    mov 12(%edx), %ebp
    mov 16(%edx), %esp
    jmp *20(%edx)

.global setjmp
.set setjmp,kix_setjmp
.global longjmp
.set longjmp,kix_longjmp

.section .note.GNU-stack,"",@progbits
