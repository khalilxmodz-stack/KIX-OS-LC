#ifndef KIX_PROGRAM_HPP
#define KIX_PROGRAM_HPP
#include "types.hpp"
u32 program_spawn(const char* path);
bool program_run(const char* path);
void program_run_all();
void program_list();
bool program_kill(u32 pid);
#endif
