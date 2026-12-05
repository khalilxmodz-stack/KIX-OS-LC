#ifndef KIX_PROGRAM_ABI_H
#define KIX_PROGRAM_ABI_H
#ifdef __cplusplus
extern "C" {
#endif
typedef struct KixProgramAPI {
    void (*putc)(char value);
    void (*puts)(const char* text);
    void* (*alloc)(unsigned int size);
    void (*free)(void* pointer);
    void (*yield)(void);
    void (*sleep)(unsigned int ticks);
} KixProgramAPI;
void _start(const KixProgramAPI* api);
#ifdef __cplusplus
}
#endif
#endif
