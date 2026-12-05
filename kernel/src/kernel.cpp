#include "console.hpp"
#include "shell.hpp"
#include "types.hpp"

static const u32 MULTIBOOT_BOOTLOADER_MAGIC = 0x2BADB002u;

extern "C" void kernel_main(u32 boot_magic, u32 multiboot_info) {
    (void)multiboot_info;

    console_init();
    console_write_line("KIX OS");
    console_write_line("Custom x86 kernel - version 0.1");
    console_write_line("--------------------------------");
    
    if (boot_magic != MULTIBOOT_BOOTLOADER_MAGIC) {
        console_write_line("Warning: unexpected Multiboot boot magic.");
    } else {
        console_write_line("Boot protocol: Multiboot 1 verified.");
    }

    console_write_line("Console: VGA text mode");
    console_write_line("Keyboard: PS/2 polling");
    console_write_line("Type 'help' to begin.");
    console_write_line("");

    shell_run();

    for (;;) {
        asm volatile ("cli; hlt");
    }
}
