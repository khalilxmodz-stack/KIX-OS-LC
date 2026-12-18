#ifndef KIX_HTML_VIEWER_HPP
#define KIX_HTML_VIEWER_HPP
#include "types.hpp"
bool html_viewer_open(const char* path);
void html_viewer_close();
bool html_viewer_is_open();
const char* html_viewer_filename();
void html_viewer_draw(u32 x,u32 y,u32 width,u32 height,u32 scroll);
u32 html_viewer_line_count(u32 width);
#endif
