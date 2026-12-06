#ifndef KIX_PAINT_HPP
#define KIX_PAINT_HPP

#include "types.hpp"

bool paint_app_open();
bool paint_app_import_rgb24(const u8* rgb,u32 width,u32 height);
void paint_app_close();
void paint_app_draw(u32 x, u32 y, u32 width, u32 height);
bool paint_app_key(int key, u32 x, u32 y, u32 width, u32 height);
bool paint_app_mouse(u32 mouse_x, u32 mouse_y, u8 buttons);

#endif
