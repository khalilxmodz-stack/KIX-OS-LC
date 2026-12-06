#include "kix_program.h"

typedef unsigned int u32;

static u32 call_syscall(u32 number, u32 argument) {
    u32 result = number;
    __asm__ volatile("int $0x80" : "+a"(result) : "b"(argument) : "memory", "cc");
    return result;
}

void _start(const KixProgramAPI* api) {
    const u32 error = 0xFFFFFFFFu;
    u32 failures = 0;

    if (call_syscall(0xFFFFFFFFu, 0u) != error) ++failures;
    if (call_syscall(2u, 256u) != error) ++failures;
    if (call_syscall(3u, 0xC0000000u) != error) ++failures;
    if (call_syscall(3u, 0xFFFFFFFCu) != error) ++failures;
    if (call_syscall(5u, 0x00100001u) != 0u) ++failures;

    char* allocation = (char*)api->alloc(4096u);
    if (!allocation) {
        ++failures;
    } else {
        allocation[0] = 'K';
        if (call_syscall(6u, (u32)allocation + 1u) != error) ++failures;
        if (call_syscall(6u, (u32)allocation) != 0u) ++failures;
        if (call_syscall(6u, (u32)allocation) != error) ++failures;
    }

    char* cross_page = (char*)api->alloc(8192u);
    if (!cross_page) {
        ++failures;
    } else {
        char* text = cross_page + 4094u;
        text[0] = 'C'; text[1] = 'R'; text[2] = 'O';
        text[3] = 'S'; text[4] = 'S'; text[5] = 0;
        if (call_syscall(3u, (u32)text) != 0u) ++failures;
        if (call_syscall(6u, (u32)cross_page) != 0u) ++failures;
    }

    char* unterminated = (char*)api->alloc(2048u);
    if (!unterminated) {
        ++failures;
    } else {
        for (u32 i = 0; i < 2048u; ++i) unterminated[i] = 'X';
        if (call_syscall(3u, (u32)unterminated) != error) ++failures;
        if (call_syscall(6u, (u32)unterminated) != 0u) ++failures;
    }

    if (call_syscall(7u, 0u) != 0u) ++failures;
    if (!failures) api->puts("\nSYSCALL_BOUNDARY_PASS\n");
    else api->puts("\nSYSCALL_BOUNDARY_FAIL\n");
}
