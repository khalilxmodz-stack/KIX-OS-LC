#ifndef KIX_ARCH_HPP
#define KIX_ARCH_HPP
#include "types.hpp"
struct TrapFrame {
    u32 gs, fs, es, ds;
    u32 edi, esi, ebp, saved_esp, ebx, edx, ecx, eax;
    u32 vector, error;
    u32 eip, cs, eflags, useresp, ss;
};
void arch_init();
void arch_enable_interrupts();
void arch_disable_interrupts();
void arch_set_kernel_stack(u32 stack_top);
u32 arch_read_cr2();
void arch_ui_sound(u32 kind);
bool arch_speaker_tone(u32 owner,u32 frequency,u32 duration_ticks);
void arch_speaker_stop(u32 owner);
#endif
