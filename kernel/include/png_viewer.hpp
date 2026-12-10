#ifndef KIX_PNG_VIEWER_HPP
#define KIX_PNG_VIEWER_HPP

#include "types.hpp"

bool png_viewer_open(const char* filename);
void png_viewer_close();
void png_viewer_draw(u32 x, u32 y, u32 width, u32 height);
bool png_viewer_key(int key);
const char* png_viewer_filename();
bool png_viewer_apply_wallpaper();

#endif
