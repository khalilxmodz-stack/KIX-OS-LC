#include "arch.hpp"
#include "console.hpp"
#include "process.hpp"
#include "service.hpp"
namespace {
struct __attribute__((packed)) TablePointer{u16 limit;u32 base;};
struct __attribute__((packed)) Tss32{
 u32 previous,esp0,ss0,esp1,ss1,esp2,ss2,cr3,eip,eflags;
 u32 eax,ecx,edx,ebx,esp,ebp,esi,edi,es,cs,ss,ds,fs,gs,ldt;
 u16 trap,iomap;
};
struct __attribute__((packed)) IdtGate{u16 offset_low,selector;u8 zero,attributes;u16 offset_high;};
u64 gdt[6] __attribute__((aligned(8)));
IdtGate idt[256] __attribute__((aligned(16)));
Tss32 tss;
#define DECL_ISR(n) extern "C" void isr##n();
DECL_ISR(0) DECL_ISR(1) DECL_ISR(2) DECL_ISR(3) DECL_ISR(4) DECL_ISR(5)
DECL_ISR(6) DECL_ISR(7) DECL_ISR(8) DECL_ISR(9) DECL_ISR(10) DECL_ISR(11)
DECL_ISR(12) DECL_ISR(13) DECL_ISR(14) DECL_ISR(15) DECL_ISR(16) DECL_ISR(17)
DECL_ISR(18) DECL_ISR(19) DECL_ISR(20) DECL_ISR(21) DECL_ISR(22) DECL_ISR(23)
DECL_ISR(24) DECL_ISR(25) DECL_ISR(26) DECL_ISR(27) DECL_ISR(28) DECL_ISR(29)
DECL_ISR(30) DECL_ISR(31)
#undef DECL_ISR
extern "C" void irq0();extern "C" void isr128();extern "C" void isr129();
inline void outb(u16 port,u8 value){asm volatile("outb %0,%1"::"a"(value),"Nd"(port));}
 inline u8 inb(u16 port){u8 value;asm volatile("inb %1,%0":"=a"(value):"Nd"(port));return value;}
 volatile u32 speaker_stop_tick=0,last_sound_tick=0,speaker_owner=0;
 void speaker_tick(){if(speaker_stop_tick&&service_uptime_ticks()>=speaker_stop_tick){outb(0x61,(u8)(inb(0x61)&(u8)~3u));speaker_stop_tick=0;speaker_owner=0;}}
void set_gate(u32 n,void(*handler)(),u8 attr){
 u32 a=(u32)handler;idt[n].offset_low=(u16)a;idt[n].selector=0x08;idt[n].zero=0;
 idt[n].attributes=attr;idt[n].offset_high=(u16)(a>>16);
}
void remap_pic(){
 outb(0x20,0x11);outb(0xA0,0x11);outb(0x21,0x20);outb(0xA1,0x28);
 outb(0x21,0x04);outb(0xA1,0x02);outb(0x21,0x01);outb(0xA1,0x01);
 outb(0x21,0xFE);outb(0xA1,0xFF);
}
void init_pit(){
 const u16 divisor=11932u;outb(0x43,0x36);outb(0x40,(u8)divisor);outb(0x40,(u8)(divisor>>8));
}
void set_tss_descriptor(){
 u32 base=(u32)&tss,limit=(u32)sizeof(Tss32)-1u;
 gdt[5]=(u64)(limit&0xFFFFu)|((u64)(base&0xFFFFFFu)<<16)|((u64)0x89u<<40)|
        ((u64)((limit>>16)&0x0Fu)<<48)|((u64)((base>>24)&0xFFu)<<56);
}
void write_decimal(u32 value){
 char digits[11];u32 count=0;if(!value){console_put_char('0');return;}
 while(value&&count<10u){digits[count++]=(char)('0'+value%10u);value/=10u;}
 while(count)console_put_char(digits[--count]);
}
void write_hex(u32 value){
 const char h[]="0123456789ABCDEF";
 for(i32 shift=28;shift>=0;shift-=4)console_put_char(h[(value>>(u32)shift)&15u]);
}
void write_page_fault_reason(u32 error){
 console_write(" (");console_write((error&1u)?"protection":"not-present");
 console_write((error&2u)?" write":" read");
 console_write((error&4u)?" user":" supervisor");
 if(error&8u)console_write(" reserved-bit");
 if(error&16u)console_write(" instruction-fetch");
 console_write(")");
}
void panic_exception(TrapFrame* frame){
 console_write("KIX kernel exception vector ");write_decimal(frame->vector);
 console_write(" error 0x");write_hex(frame->error);
 console_write(" EIP 0x");write_hex(frame->eip);
 if(frame->vector==14u){console_write(" CR2 0x");write_hex(arch_read_cr2());write_page_fault_reason(frame->error);}
 console_write_line("; system halted.");arch_disable_interrupts();
 for(;;)asm volatile("hlt");
}
}
void arch_init(){
 arch_disable_interrupts();
 gdt[0]=0;gdt[1]=0x00CF9A000000FFFFull;gdt[2]=0x00CF92000000FFFFull;
 gdt[3]=0x00CFFA000000FFFFull;gdt[4]=0x00CFF2000000FFFFull;
 tss={};tss.ss0=0x10u;tss.iomap=(u16)sizeof(Tss32);set_tss_descriptor();
 TablePointer gdtr={(u16)(sizeof(gdt)-1u),(u32)gdt};
 asm volatile("lgdt %0\nljmp $0x08, $1f\n1:\nmov $0x10, %%ax\nmov %%ax, %%ds\nmov %%ax, %%es\nmov %%ax, %%fs\nmov %%ax, %%gs\nmov %%ax, %%ss"::"m"(gdtr):"eax","memory");
 asm volatile("mov $0x28, %%ax; ltr %%ax":::"eax","memory");
 for(u32 i=0;i<256u;++i){idt[i].offset_low=0;idt[i].selector=0;idt[i].zero=0;idt[i].attributes=0;idt[i].offset_high=0;}
 void (*exceptions[32])()={
  isr0,isr1,isr2,isr3,isr4,isr5,isr6,isr7,isr8,isr9,isr10,isr11,isr12,isr13,isr14,isr15,
  isr16,isr17,isr18,isr19,isr20,isr21,isr22,isr23,isr24,isr25,isr26,isr27,isr28,isr29,isr30,isr31
 };
 for(u32 i=0;i<32u;++i)set_gate(i,exceptions[i],0x8E);
 set_gate(32,irq0,0x8E);set_gate(128,isr128,0xEE);set_gate(129,isr129,0x8E);
 TablePointer idtr={(u16)(sizeof(idt)-1u),(u32)idt};asm volatile("lidt %0"::"m"(idtr):"memory");
 remap_pic();init_pit();
}
void arch_ui_sound(u32 kind){const u32 now=service_uptime_ticks();if(speaker_owner||(last_sound_tick&&now-last_sound_tick<2u))return;last_sound_tick=now;const u32 hz=kind==2u?660u:1040u,divisor=1193182u/hz;outb(0x43,0xB6u);outb(0x42,(u8)divisor);outb(0x42,(u8)(divisor>>8));outb(0x61,(u8)(inb(0x61)|3u));speaker_stop_tick=now+2u;}
bool arch_speaker_tone(u32 owner,u32 frequency,u32 duration_ticks){
 if(!owner||frequency<80u||frequency>4000u||!duration_ticks||duration_ticks>300u)return false;
 if(speaker_owner&&speaker_owner!=owner)return false;const u32 divisor=1193182u/frequency;if(!divisor)return false;
 outb(0x43,0xB6u);outb(0x42,(u8)divisor);outb(0x42,(u8)(divisor>>8));outb(0x61,(u8)(inb(0x61)|3u));
 speaker_owner=owner;speaker_stop_tick=service_uptime_ticks()+duration_ticks;return true;
}
void arch_speaker_stop(u32 owner){if(!owner||speaker_owner!=owner)return;outb(0x61,(u8)(inb(0x61)&(u8)~3u));speaker_owner=0;speaker_stop_tick=0;}
void arch_enable_interrupts(){asm volatile("sti":::"memory");}
void arch_disable_interrupts(){asm volatile("cli":::"memory");}
void arch_set_kernel_stack(u32 top){tss.esp0=top;}
u32 arch_read_cr2(){u32 value;asm volatile("mov %%cr2,%0":"=r"(value));return value;}
extern "C" TrapFrame* interrupt_dispatch(TrapFrame* frame){
 if(!frame)return frame;
 if(frame->vector==32u){
  outb(0x20,0x20);service_timer_tick();speaker_tick();process_timer_tick();
  if((frame->cs&3u)==3u)return process_schedule_from_interrupt(frame);
  return frame;
 }
 if(frame->vector==128u)return process_syscall(frame);
 if(frame->vector==129u)return process_schedule_from_interrupt(frame);
 if(frame->vector<32u){
  if((frame->cs&3u)==3u){
   console_write("User process exception vector ");write_decimal(frame->vector);
   console_write(" error 0x");write_hex(frame->error);
   if(frame->vector==14u){console_write(" CR2 0x");write_hex(arch_read_cr2());write_page_fault_reason(frame->error);}
   console_write_line("; terminating process.");return process_fault(frame);
  }
  panic_exception(frame);
 }
 return frame;
}
