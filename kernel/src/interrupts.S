.code32
.section .text
.extern interrupt_dispatch
.macro ISR_NOERR name, number
.global \name
\name:
    pushl $0
    pushl $\number
    jmp isr_common
.endm
.macro ISR_ERR name, number
.global \name
\name:
    pushl $\number
    jmp isr_common
.endm
ISR_NOERR isr0, 0
ISR_NOERR isr1, 1
ISR_NOERR isr2, 2
ISR_NOERR isr3, 3
ISR_NOERR isr4, 4
ISR_NOERR isr5, 5
ISR_NOERR isr6, 6
ISR_NOERR isr7, 7
ISR_ERR isr8, 8
ISR_NOERR isr9, 9
ISR_ERR isr10, 10
ISR_ERR isr11, 11
ISR_ERR isr12, 12
ISR_ERR isr13, 13
ISR_ERR isr14, 14
ISR_NOERR isr15, 15
ISR_NOERR isr16, 16
ISR_ERR isr17, 17
ISR_NOERR isr18, 18
ISR_NOERR isr19, 19
ISR_NOERR isr20, 20
ISR_NOERR isr21, 21
ISR_NOERR isr22, 22
ISR_NOERR isr23, 23
ISR_NOERR isr24, 24
ISR_NOERR isr25, 25
ISR_NOERR isr26, 26
ISR_NOERR isr27, 27
ISR_NOERR isr28, 28
ISR_NOERR isr29, 29
ISR_NOERR isr30, 30
ISR_NOERR isr31, 31
ISR_NOERR irq0, 32
ISR_NOERR isr128, 128
ISR_NOERR isr129, 129
isr_common:
    pushal
    push %ds
    push %es
    push %fs
    push %gs
    cld
    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %fs
    movw %ax, %gs
    pushl %esp
    call interrupt_dispatch
    addl $4, %esp
    movl %eax, %esp
    pop %gs
    pop %fs
    pop %es
    pop %ds
    popal
    addl $8, %esp
    iret
.section .note.GNU-stack,"",@progbits
