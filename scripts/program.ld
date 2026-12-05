OUTPUT_FORMAT(elf32-i386)
ENTRY(_start)
SECTIONS
{
    /* Every process maps its image at this user virtual base. */
    . = 0x40000000;
    __kix_base = .;
    .text : ALIGN(16) { KEEP(*(.text.start)) *(.text*) }
    .rodata : ALIGN(16) { *(.rodata*) }
    .data : ALIGN(16) { *(.data*) }
    __kix_file_end = .;
    .bss : ALIGN(16) {
        __kix_bss_start = .;
        *(COMMON)
        *(.bss*)
        __kix_bss_end = .;
    }
    __kix_memory_end = .;
}
