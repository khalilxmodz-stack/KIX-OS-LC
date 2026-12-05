#include "console.hpp"
#include "types.hpp"

namespace {
    const u32 VGA_WIDTH = 80;
    const u32 VGA_HEIGHT = 25;
    volatile u16* const VGA_MEMORY = (volatile u16*)0xB8000;

    u32 cursor_x = 0;
    u32 cursor_y = 0;
    u8 terminal_color = 0x0A;

    u16 make_cell(char value) {
        return (u16)value | ((u16)terminal_color << 8);
    }

    void scroll_if_needed() {
        if (cursor_y < VGA_HEIGHT) {
            return;
        }

        for (u32 row = 1; row < VGA_HEIGHT; ++row) {
            for (u32 column = 0; column < VGA_WIDTH; ++column) {
                VGA_MEMORY[(row - 1) * VGA_WIDTH + column] =
                    VGA_MEMORY[row * VGA_WIDTH + column];
            }
        }

        for (u32 column = 0; column < VGA_WIDTH; ++column) {
            VGA_MEMORY[(VGA_HEIGHT - 1) * VGA_WIDTH + column] = make_cell(' ');
        }

        cursor_y = VGA_HEIGHT - 1;
    }
}

void console_init() {
    cursor_x = 0;
    cursor_y = 0;
    console_clear();
}

void console_clear() {
    for (u32 i = 0; i < VGA_WIDTH * VGA_HEIGHT; ++i) {
        VGA_MEMORY[i] = make_cell(' ');
    }

    cursor_x = 0;
    cursor_y = 0;
}

void console_put_char(char value) {
    if (value == '\n') {
        cursor_x = 0;
        ++cursor_y;
    } else if (value == '\r') {
        cursor_x = 0;
    } else if (value == '\t') {
        const u32 next_tab = (cursor_x + 4u) & ~3u;
        while (cursor_x < next_tab) {
            console_put_char(' ');
        }
        return;
    } else if (value == '\b') {
        console_backspace();
        return;
    } else {
        VGA_MEMORY[cursor_y * VGA_WIDTH + cursor_x] = make_cell(value);
        ++cursor_x;

        if (cursor_x >= VGA_WIDTH) {
            cursor_x = 0;
            ++cursor_y;
        }
    }

    scroll_if_needed();
}

void console_backspace() {
    if (cursor_x == 0) {
        if (cursor_y == 0) {
            return;
        }
        --cursor_y;
        cursor_x = VGA_WIDTH - 1;
    } else {
        --cursor_x;
    }

    VGA_MEMORY[cursor_y * VGA_WIDTH + cursor_x] = make_cell(' ');
}

void console_write(const char* text) {
    if (text == 0) {
        return;
    }

    while (*text != '\0') {
        console_put_char(*text);
        ++text;
    }
}

void console_write_line(const char* text) {
    console_write(text);
    console_put_char('\n');
}
