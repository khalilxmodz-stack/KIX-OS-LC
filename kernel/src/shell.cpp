#include "console.hpp"
#include "editor.hpp"
#include "filesystem.hpp"
#include "keyboard.hpp"
#include "memory.hpp"
#include "shell.hpp"
#include "types.hpp"

namespace {
    bool text_equals(const char* left, const char* right) {
        while (*left != '\0' && *right != '\0') {
            if (*left != *right) return false;
            ++left;
            ++right;
        }
        return *left == '\0' && *right == '\0';
    }

    void write_number(u32 value) {
        char digits[11];
        u32 count = 0;
        if (value == 0) {
            console_put_char('0');
            return;
        }
        while (value != 0 && count < sizeof(digits)) {
            digits[count++] = (char)('0' + (value % 10u));
            value /= 10u;
        }
        while (count != 0) {
            console_put_char(digits[--count]);
        }
    }

    void print_help() {
        console_write_line("KIX OS commands:");
        console_write_line("  help              Show this help");
        console_write_line("  clear             Clear the console");
        console_write_line("  about             About KIX OS");
        console_write_line("  version           Show version");
        console_write_line("  echo TEXT         Print text");
        console_write_line("  cpu               Show CPU target");
        console_write_line("  mem               Show physical memory usage");
        console_write_line("  ls [PATH]         List a FAT32 directory");
        console_write_line("  cd [PATH]         Change directory (empty = root)");
        console_write_line("  pwd               Show current directory");
        console_write_line("  mkdir NAME        Create a directory");
        console_write_line("  touch NAME        Create an empty file");
        console_write_line("  cat NAME          Print a text file");
        console_write_line("  rm NAME           Remove a file or empty directory");
        console_write_line("  nano NAME         Edit a text file");
        console_write_line("  reboot            Restart the computer");
        console_write_line("  halt              Halt the CPU");
        console_write_line("");
        console_write_line("FAT32 currently uses ATA PIO disks; USB mass storage is pending.");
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

    void print_memory() {
        console_write("Total usable pages: ");
        write_number(memory_total_pages());
        console_write_line("");
        console_write("Free pages:         ");
        write_number(memory_free_pages());
        console_write_line("");
        console_write("Used pages:         ");
        write_number(memory_used_pages());
        console_write_line("");
        console_write("Page size:          4096 bytes");
        console_write_line("Heap:               demand-allocated");
    }

    void print_file(const char* path) {
        static char buffer[8192];
        u32 length = 0;
        if (!filesystem_read_file(path, buffer, sizeof(buffer), &length)) {
            console_write_line("cat: cannot read file (missing, too large, or disk error).");
            return;
        }
        console_write(buffer);
        if (length == 0 || buffer[length - 1u] != '\n') {
            console_put_char('\n');
        }
    }

    void print_prompt() {
        console_write("KIX:");
        console_write(filesystem_current_path());
        console_write("> ");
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
        console_write_line("C++ kernel, physical memory manager and FAT32 filesystem.");
        console_write_line("Made by khalilxmodz.");
    } else if (text_equals(command_line, "version")) {
        console_write_line("KIX OS 0.2-dev (memory, ATA and FAT32)");
    } else if (text_equals(command_line, "echo")) {
        console_write_line(arguments);
    } else if (text_equals(command_line, "cpu")) {
        console_write_line("Kernel target: x86 protected mode, 32-bit.");
        console_write_line("Storage driver: polling ATA PIO (LBA28).");
    } else if (text_equals(command_line, "mem")) {
        print_memory();
    } else if (text_equals(command_line, "ls")) {
        if (!filesystem_ready()) {
            console_write_line("ls: no FAT32 volume mounted.");
        } else {
            filesystem_list(arguments);
        }
    } else if (text_equals(command_line, "cd")) {
        if (!filesystem_ready()) {
            console_write_line("cd: no FAT32 volume mounted.");
        } else if (!filesystem_change_directory(arguments)) {
            console_write_line("cd: directory not found.");
        }
    } else if (text_equals(command_line, "pwd")) {
        console_write_line(filesystem_current_path());
    } else if (text_equals(command_line, "mkdir")) {
        if (*arguments == '\0') {
            console_write_line("mkdir: filename required.");
        } else if (filesystem_make_directory(arguments)) {
            console_write_line("Directory created.");
        } else {
            console_write_line("mkdir: failed (name exists, invalid 8.3 name, or disk full).");
        }
    } else if (text_equals(command_line, "touch")) {
        if (*arguments == '\0') {
            console_write_line("touch: filename required.");
        } else if (filesystem_touch(arguments)) {
            console_write_line("File ready.");
        } else {
            console_write_line("touch: failed (invalid name or disk error).");
        }
    } else if (text_equals(command_line, "cat")) {
        if (*arguments == '\0') {
            console_write_line("cat: filename required.");
        } else {
            print_file(arguments);
        }
    } else if (text_equals(command_line, "rm")) {
        if (*arguments == '\0') {
            console_write_line("rm: filename required.");
        } else if (filesystem_remove(arguments)) {
            console_write_line("Removed.");
        } else {
            console_write_line("rm: failed (directory not empty, missing item, or disk error).");
        }
    } else if (text_equals(command_line, "nano")) {
        if (*arguments == '\0') {
            console_write_line("nano: filename required.");
        } else if (!filesystem_ready()) {
            console_write_line("nano: no FAT32 volume mounted.");
        } else {
            editor_run(arguments);
        }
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

void shell_run() {
    char command_line[128];

    for (;;) {
        u32 length = 0;
        print_prompt();

        for (;;) {
            const int key = keyboard_get_key();

            if (key == '\n') {
                console_put_char('\n');
                command_line[length] = '\0';
                shell_execute(command_line);
                break;
            }

            if (key == '\b') {
                if (length > 0) {
                    --length;
                    command_line[length] = '\0';
                    console_backspace();
                }
                continue;
            }

            if (key >= 32 && key <= 126) {
                if (length + 1u < sizeof(command_line)) {
                    command_line[length++] = (char)key;
                    console_put_char((char)key);
                }
            }
        }
    }
}
