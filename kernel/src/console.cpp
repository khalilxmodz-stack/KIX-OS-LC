#include "console.hpp"

namespace {
    const u32 VGA_WIDTH = 80;
    const u32 VGA_HEIGHT = 25;
    volatile u16* const VGA_MEMORY = (volatile u16*)0xB8000;

    u32 cursor_x = 0;
    u32 cursor_y = 0;
    u8 terminal_color = 0x0A;

    inline void outb(u16 port, u8 value) {
        asm volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
    }

    u16 make_cell(char value) {
        return (u16)(u8)value | ((u16)terminal_color << 8);
    }

    void update_hardware_cursor() {
        const u16 position = (u16)(cursor_y * VGA_WIDTH + cursor_x);
        outb(0x3D4, 0x0F);
        outb(0x3D5, (u8)(position & 0xFFu));
        outb(0x3D4, 0x0E);
        outb(0x3D5, (u8)(position >> 8));
    }

    void scroll_if_needed() {
        if (cursor_y < VGA_HEIGHT) {
            return;
        }

        for (u32 row = 1; row < VGA_HEIGHT; ++row) {
            for (u32 column = 0; column < VGA_WIDTH; ++column) {
                VGA_MEMORY[(row - 1u) * VGA_WIDTH + column] =
                    VGA_MEMORY[row * VGA_WIDTH + column];
            }
        }

        for (u32 column = 0; column < VGA_WIDTH; ++column) {
            VGA_MEMORY[(VGA_HEIGHT - 1u) * VGA_WIDTH + column] = make_cell(' ');
        }

        cursor_y = VGA_HEIGHT - 1u;
    }
}

void console_init() {
    cursor_x = 0;
    cursor_y = 0;
    terminal_color = 0x0A;
    console_clear();
}

void console_clear() {
    for (u32 i = 0; i < VGA_WIDTH * VGA_HEIGHT; ++i) {
        VGA_MEMORY[i] = make_cell(' ');
    }
    cursor_x = 0;
    cursor_y = 0;
    update_hardware_cursor();
}

void console_put_char(char value) {
    outb(0x00E9u, (u8)value);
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
    update_hardware_cursor();
}

void console_backspace() {
    if (cursor_x == 0) {
        if (cursor_y == 0) {
            return;
        }
        --cursor_y;
        cursor_x = VGA_WIDTH - 1u;
    } else {
        --cursor_x;
    }

    VGA_MEMORY[cursor_y * VGA_WIDTH + cursor_x] = make_cell(' ');
    update_hardware_cursor();
}

void console_write(const char* text) {
    if (text == 0) {
        return;
    }
    while (*text != '\0') {
        console_put_char(*text++);
    }
}

void console_write_line(const char* text) {
    console_write(text);
    console_put_char('\n');
}

void console_set_color(u8 color) {
    terminal_color = color;
}

void console_set_cursor(u32 x, u32 y) {
    if (x >= VGA_WIDTH) {
        x = VGA_WIDTH - 1u;
    }
    if (y >= VGA_HEIGHT) {
        y = VGA_HEIGHT - 1u;
    }
    cursor_x = x;
    cursor_y = y;
    update_hardware_cursor();
}

void console_get_cursor(u32* x, u32* y) {
    if (x != 0) {
        *x = cursor_x;
    }
    if (y != 0) {
        *y = cursor_y;
    }
}

void console_fill_row(u32 row, char value) {
    if (row >= VGA_HEIGHT) {
        return;
    }
    for (u32 column = 0; column < VGA_WIDTH; ++column) {
        VGA_MEMORY[row * VGA_WIDTH + column] = make_cell(value);
    }
}
