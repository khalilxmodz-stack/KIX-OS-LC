.set MULTIBOOT_MAGIC, 0x1BADB002
.set MULTIBOOT_FLAGS, 0x00000007
.set MULTIBOOT_CHECKSUM, -(MULTIBOOT_MAGIC + MULTIBOOT_FLAGS)

.section .multiboot,"a"
.align 4
.long MULTIBOOT_MAGIC
.long MULTIBOOT_FLAGS
.long MULTIBOOT_CHECKSUM
.long 0
.long 1280
.long 720
.long 32

.section .bss
.align 16
stack_bottom:
.skip 16384
stack_top:

.section .text
.global _start
.type _start, @function
.extern kernel_main

_start:
    cli
    mov $stack_top, %esp
    xor %ebp, %ebp

    # Multiboot passes the magic value in EAX and info pointer in EBX.
    push %ebx
    push %eax
    call kernel_main

    add $8, %esp

halt_loop:
    cli
    hlt
    jmp halt_loop

.size _start, . - _start

.section .note.GNU-stack,"",@progbits
