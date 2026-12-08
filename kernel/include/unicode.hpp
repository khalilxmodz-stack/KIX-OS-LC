#ifndef KIX_UNICODE_HPP
#define KIX_UNICODE_HPP
#include "types.hpp"
bool unicode_font_load(const char* path);
bool unicode_font_ensure_loaded();
bool unicode_font_active();
u32 unicode_font_glyph_count();
bool unicode_font_get_glyph(u32 codepoint,const u8** bitmap,u32* width,u32* height,u32* row_bytes);
bool unicode_font_self_test();
#endif
