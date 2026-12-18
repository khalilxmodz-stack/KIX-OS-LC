#ifndef KIX_MODULE_API_HPP
#define KIX_MODULE_API_HPP
typedef unsigned int kix_u32;
extern "C" void kix_console_write(const char* text);
extern "C" void kix_console_write_line(const char* text);
extern "C" void* kix_alloc(kix_u32 size);
extern "C" void kix_free(void* pointer);
extern "C" kix_u32 kix_uptime_ticks();
extern "C" bool kix_module_init();
extern "C" void kix_module_exit();
#endif
