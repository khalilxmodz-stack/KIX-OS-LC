#ifndef KIX_CONSOLE_HPP
#define KIX_CONSOLE_HPP

#include "types.hpp"

bool console_enable_framebuffer(u32 multiboot_info_address);
bool console_gui_available();
u32 console_gui_screen_width();
u32 console_gui_screen_height();
u32 console_gui_wallpaper_theme();
bool console_gui_wallpaper_has_image();
void console_gui_set_wallpaper_theme(u32 theme);
void console_gui_set_wallpaper_image(const u8* rgb, u32 width, u32 height);
void console_gui_fill_rect(u32 x, u32 y, u32 width, u32 height, u32 rgb);
void console_gui_blend_rect(u32 x, u32 y, u32 width, u32 height, u32 rgb, u8 alpha);
void console_gui_draw_text(u32 x, u32 y, const char* text, u32 rgb);
void console_gui_draw_char(u32 x, u32 y, char value, u32 rgb);
void console_gui_blit_rgb24_scaled(u32 x, u32 y, u32 width, u32 height,
    const u8* source, u32 source_width, u32 source_height);
void console_gui_blit_rgb24_region(u32 x, u32 y, const u8* source,
    u32 source_width, u32 source_height, u32 source_x, u32 source_y,
    u32 region_width, u32 region_height, u32 scale);
void console_gui_blit_rgb24_scaled_clipped(u32 x, u32 y, u32 width, u32 height,
    const u8* source, u32 source_width, u32 source_height,
    u32 clip_x, u32 clip_y, u32 clip_width, u32 clip_height);
void console_gui_redraw();
void console_gui_draw_taskbar();
void console_gui_clock_update();
void console_gui_terminal_set_visible(bool visible);
bool console_gui_terminal_visible();
void console_gui_begin_window_update(u32 x, u32 y, u32 width, u32 height);
void console_gui_end_window_update();
void console_gui_redraw_region(u32 x, u32 y, u32 width, u32 height);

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
