#include "kix_program.h"

typedef unsigned int u32;

static u32 call_syscall(u32 number, u32 argument) {
    u32 result = number;
    __asm__ volatile("int $0x80" : "+a"(result) : "b"(argument) : "memory", "cc");
    return result;
}

static u32 call_syscall2(u32 number, u32 first, u32 second) {
    u32 result = number;
    __asm__ volatile("int $0x80" : "+a"(result) : "b"(first), "c"(second) : "memory", "cc");
    return result;
}

void _start(const KixProgramAPI* api) {
    const u32 error = 0xFFFFFFFFu;
    u32 failures = 0;

    const u32 own_pid = api->get_pid();
    const u32 own_handle = api->get_handle();
    const u32 stale_handle = own_handle ^ 0x100u;
    if (!own_pid || !own_handle) ++failures;
    if (call_syscall(8u, 0u) != own_pid) ++failures;
    if (call_syscall(9u, 0u) != own_handle) ++failures;

    /* DF is user-modifiable. Verify the syscall return frame clears it. */
    u32 df_return_pid = 0, returned_flags = 0;
    __asm__ volatile(
        "std\n\t"
        "movl $8, %%eax\n\t"
        "xorl %%ebx, %%ebx\n\t"
        "int $0x80\n\t"
        "pushfl\n\t"
        "popl %1\n\t"
        "cld"
        : "=a"(df_return_pid), "=r"(returned_flags)
        :
        : "ebx", "memory", "cc");
    if (df_return_pid != own_pid || (returned_flags & (1u << 10))) ++failures;
    if (!api->can_access(own_handle, KIX_PROCESS_ACCESS_QUERY)) ++failures;
    if (api->can_access(own_handle, KIX_PROCESS_ACCESS_TERMINATE)) ++failures;
    if (api->can_access(stale_handle, KIX_PROCESS_ACCESS_QUERY)) ++failures;
    if (api->can_access(0xFFFFFFFFu, KIX_PROCESS_ACCESS_QUERY)) ++failures;
    if (api->can_access(own_handle, 4u)) ++failures;
    if (call_syscall2(10u, own_handle, KIX_PROCESS_ACCESS_QUERY) != 1u) ++failures;
    if (call_syscall2(10u, own_handle, KIX_PROCESS_ACCESS_TERMINATE) != 0u) ++failures;
    if (call_syscall2(10u, own_handle, 4u) != 0u) ++failures;
    if ((u32)api->terminate(own_handle) != error) ++failures;
    if ((u32)api->terminate(stale_handle) != error) ++failures;
    if (call_syscall(11u, stale_handle) != error) ++failures;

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

    for (u32 i = 0; i < 64u; ++i) {
        char* churn = (char*)api->alloc(4096u);
        if (!churn) {
            ++failures;
            continue;
        }
        churn[0] = (char)(i + 1u);
        if (call_syscall(6u, (u32)churn) != 0u) ++failures;
        if (call_syscall(6u, (u32)churn) != error) ++failures;
    }

    char* recycled = (char*)api->alloc(4096u);
    if (!recycled) {
        ++failures;
    } else {
        recycled[0] = 'R';
        if (call_syscall(6u, (u32)recycled) != 0u) ++failures;
        char* replacement = (char*)api->alloc(4096u);
        if (!replacement) {
            ++failures;
        } else {
            if ((u32)replacement != (u32)recycled || replacement[0] != 0) ++failures;
            if (call_syscall(6u, (u32)replacement) != 0u) ++failures;
        }
    }
    if (!failures) api->puts("\nSYSCALL_BOUNDARY_PASS\n");
    else api->puts("\nSYSCALL_BOUNDARY_FAIL\n");
}
