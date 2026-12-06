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
    unsigned int (*get_pid)(void);
    unsigned int (*get_handle)(void);
    int (*can_access)(unsigned int target_handle, unsigned int rights);
    int (*terminate)(unsigned int target_handle);
} KixProgramAPI;
#define KIX_PROCESS_ACCESS_QUERY 1u
#define KIX_PROCESS_ACCESS_TERMINATE 2u
void _start(const KixProgramAPI* api);
#ifdef __cplusplus
}
#endif
#endif
