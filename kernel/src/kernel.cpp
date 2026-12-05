#include "console.hpp"
#include "filesystem.hpp"
#include "memory.hpp"
#include "shell.hpp"
#include "types.hpp"

static const u32 MULTIBOOT_BOOTLOADER_MAGIC = 0x2BADB002u;

extern "C" void kernel_main(u32 boot_magic, u32 multiboot_info) {
    console_init();
    console_write_line("KIX OS 0.5-dev");
    console_write_line("Custom x86 kernel");
    console_write_line("------------------------------");

    if (boot_magic != MULTIBOOT_BOOTLOADER_MAGIC) {
        console_write_line("Warning: unexpected Multiboot boot magic.");
    } else {
        console_write_line("Boot protocol: Multiboot 1 verified.");
    }

    memory_init(multiboot_info);
    console_write_line("Memory manager: initialized.");
    console_write("Free physical pages: ");
    u32 pages = memory_free_pages();
    char digits[11];
    u32 count = 0;
    if (pages == 0) {
        console_put_char('0');
    } else {
        while (pages != 0 && count < sizeof(digits)) {
            digits[count++] = (char)('0' + (pages % 10u));
            pages /= 10u;
        }
        while (count != 0) {
            console_put_char(digits[--count]);
        }
    }
    console_put_char('\n');

    console_write_line("Console: VGA text mode");
    console_write_line("Keyboard: PS/2 polling");

    if (filesystem_init()) {
        console_write("FAT32: mounted via ");
        console_write_line(filesystem_device_name());
    } else {
        console_write_line("FAT32: no supported USB UHCI or ATA volume found.");
        console_write_line("Check USB controller type and FAT32 disk image.");
    }

    console_write_line("Type 'help' to begin.");
    console_write_line("");
    shell_run();

    for (;;) {
        asm volatile ("cli; hlt");
    }
}
