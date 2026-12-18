#ifndef KIX_EDITOR_HPP
#define KIX_EDITOR_HPP

#include "types.hpp"

void editor_run(const char* filename);
bool editor_gui_open(const char* filename);
bool editor_gui_open_assembly(const char* filename);
void editor_gui_draw(u32 x, u32 y, u32 width, u32 height);
void editor_gui_draw_update(u32 x, u32 y, u32 width, u32 height);
void editor_gui_key(int key);
bool editor_gui_is_active();
bool editor_gui_request_close();
void editor_gui_close();

#endif
