#include "console.hpp"
#include "filesystem.hpp"
#include "keyboard.hpp"
#include "shell.hpp"
#include "window.hpp"
#include "auth.hpp"

namespace {
u32 encode_input_codepoint(int value, char* output) {
    if (!output || value < 0x80 || value > 0x10FFFF ||
        (value >= 0xD800 && value <= 0xDFFF)) return 0;
    if (value <= 0x7FF) {
        output[0] = (char)(0xC0u | ((u32)value >> 6));
        output[1] = (char)(0x80u | ((u32)value & 0x3Fu));
        return 2u;
    }
    if (value <= 0xFFFF) {
        output[0] = (char)(0xE0u | ((u32)value >> 12));
        output[1] = (char)(0x80u | (((u32)value >> 6) & 0x3Fu));
        output[2] = (char)(0x80u | ((u32)value & 0x3Fu));
        return 3u;
    }
    output[0] = (char)(0xF0u | ((u32)value >> 18));
    output[1] = (char)(0x80u | (((u32)value >> 12) & 0x3Fu));
    output[2] = (char)(0x80u | (((u32)value >> 6) & 0x3Fu));
    output[3] = (char)(0x80u | ((u32)value & 0x3Fu));
    return 4u;
}
}

void shell_run() {
    char command_line[128];

    for (;;) {
        u32 length = 0;
        console_write("KIX:");
        console_write(filesystem_current_path());
        console_write("> [");
        console_write(auth_username());
        console_write("] ");

        for (;;) {
            const int key = keyboard_get_key();
            if (window_handle_key(key)) {
                continue;
            }

            if (key == '\n') {
                console_put_char('\n');
                command_line[length] = '\0';
                shell_execute(command_line);
                break;
            }

            if (key == '\b') {
                if (length > 0) {
                    do {
                        --length;
                    } while (length > 0 &&
                        (((u8)command_line[length] & 0xC0u) == 0x80u));
                    command_line[length] = '\0';
                    console_backspace();
                }
                continue;
            }

            if (key >= 32 && key <= 126 && length + 1u < sizeof(command_line)) {
                command_line[length++] = (char)key;
                console_put_char((char)key);
            } else if (key >= 0x80 && key < 0x110000 && !(key >= KEY_UP && key <= KEY_PAGE_DOWN)) {
                char encoded[4];
                const u32 count = encode_input_codepoint(key, encoded);
                if (count && length + count < sizeof(command_line)) {
                    for (u32 i = 0; i < count; ++i) {
                        command_line[length++] = encoded[i];
                        console_put_char(encoded[i]);
                    }
                }
            }
        }
    }
}
