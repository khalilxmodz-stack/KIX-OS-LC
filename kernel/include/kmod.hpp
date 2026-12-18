#ifndef KIX_KMOD_HPP
#define KIX_KMOD_HPP
#include "types.hpp"
bool kmod_load(const char* path);
bool kmod_unload(const char* name);
void kmod_list();
u32 kmod_count();
extern "C" void kix_console_write(const char* text);
extern "C" void kix_console_write_line(const char* text);
extern "C" void* kix_alloc(u32 size);
extern "C" void kix_free(void* pointer);
extern "C" u32 kix_uptime_ticks();
#endif
