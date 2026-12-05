#include "console.hpp"
#include "keyboard.hpp"
#include "shell.hpp"
#include "types.hpp"

namespace {
    bool text_equals(const char* left, const char* right) {
        while (*left != '\0' && *right != '\0') {
            if (*left != *right) {
                return false;
            }
            ++left;
            ++right;
        }
        return *left == '\0' && *right == '\0';
    }

    void print_help() {
        console_write_line("KIX OS command list:");
        console_write_line("  help       Show available commands");
        console_write_line("  clear      Clear the console");
        console_write_line("  about      About KIX OS");
        console_write_line("  version    Show the OS version");
        console_write_line("  echo TEXT  Print text");
        console_write_line("  cpu        Show the kernel target");
        console_write_line("  mem        Show memory support status");
        console_write_line("  reboot     Restart the computer");
        console_write_line("  halt       Halt the CPU");
        console_write_line("");
        console_write_line("File commands and the C++ toolchain are planned.");
    }

    void reboot_system() {
        console_write_line("Restarting...");
        for (u32 i = 0; i < 100000u; ++i) {
            asm volatile ("pause");
        }
        asm volatile ("outb %0, %1" : : "a"((unsigned char)0xFE), "Nd"((unsigned short)0x64));
        for (;;) {
            asm volatile ("cli; hlt");
        }
    }

    void halt_system() {
        console_write_line("CPU halted.");
        for (;;) {
            asm volatile ("cli; hlt");
        }
    }
}

void shell_execute(char* command_line) {
    if (command_line == 0 || *command_line == '\0') {
        return;
    }

    char* arguments = command_line;
    while (*arguments != '\0' && *arguments != ' ') {
        ++arguments;
    }

    if (*arguments == ' ') {
        *arguments = '\0';
        ++arguments;
        while (*arguments == ' ') {
            ++arguments;
        }
    }

    if (text_equals(command_line, "help")) {
        print_help();
    } else if (text_equals(command_line, "clear")) {
        console_clear();
    } else if (text_equals(command_line, "about")) {
        console_write_line("KIX OS is a custom, text-mode x86 operating system.");
        console_write_line("Designed for older BIOS PCs and USB flash drives.");
        console_write_line("Made by khalilxmodz.");
    } else if (text_equals(command_line, "version")) {
        console_write_line("KIX OS 0.1 (early kernel shell)");
    } else if (text_equals(command_line, "echo")) {
        console_write_line(arguments);
    } else if (text_equals(command_line, "cpu")) {
        console_write_line("Kernel target: x86 protected mode, 32-bit.");
        console_write_line("Detailed CPU identification is not implemented yet.");
    } else if (text_equals(command_line, "mem")) {
        console_write_line("Memory map reporting is not implemented in 0.1.");
    } else if (text_equals(command_line, "reboot")) {
        reboot_system();
    } else if (text_equals(command_line, "halt")) {
        halt_system();
    } else {
        console_write("Unknown command: ");
        console_write_line(command_line);
        console_write_line("Type 'help' to see available commands.");
    }
}
