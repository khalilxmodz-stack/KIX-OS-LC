#ifndef KIX_PROCESS_HPP
#define KIX_PROCESS_HPP
#include "types.hpp"
#include "arch.hpp"
typedef u32 ProcessHandle;
enum ProcessAccessRights{
    PROCESS_ACCESS_QUERY=1u,
    PROCESS_ACCESS_TERMINATE=2u
};
struct ProcessInfo {
    u32 pid;
    u32 state;
    char name[24];
};
void process_manager_init();
u32 process_create(const char* name, const u8* image, u32 image_size, u32 memory_size, u32 entry_offset, u32 writable_offset=0xFFFFFFFFu);
void process_execute_all();
bool process_kill(u32 pid);
void process_list();
u32 process_count();
bool process_get_info(u32 index, ProcessInfo* output);
void process_reap();
bool process_self_test();
TrapFrame* process_schedule_from_interrupt(TrapFrame* frame);
TrapFrame* process_syscall(TrapFrame* frame);
TrapFrame* process_fault(TrapFrame* frame);
u32 process_current_id();
ProcessHandle process_current_handle();
bool process_handle_is_valid(ProcessHandle handle);
bool process_access_allowed(ProcessHandle actor,ProcessHandle target,u32 rights);
bool process_terminate_handle(ProcessHandle actor,ProcessHandle target);
bool process_request_terminate(ProcessHandle target);
void process_timer_tick();
#endif
