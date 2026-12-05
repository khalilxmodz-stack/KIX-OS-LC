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
ISR_NOERR isr6, 6
ISR_ERR isr13, 13
ISR_ERR isr14, 14
ISR_NOERR irq0, 32
ISR_NOERR isr128, 128
ISR_NOERR isr129, 129
isr_common:
    pushal
    push %ds
    push %es
    push %fs
    push %gs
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
