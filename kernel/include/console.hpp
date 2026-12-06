#ifndef KIX_CONSOLE_HPP
#define KIX_CONSOLE_HPP

#include "types.hpp"

bool console_enable_framebuffer(u32 multiboot_info_address);

void console_init();
void console_clear();
void console_put_char(char value);
void console_backspace();
void console_write(const char* text);
void console_write_line(const char* text);
void console_set_color(u8 color);
void console_set_cursor(u32 x, u32 y);
void console_get_cursor(u32* x, u32* y);
void console_fill_row(u32 row, char value);
void console_mouse_update(i32 dx,i32 dy,u8 buttons);

#endif
