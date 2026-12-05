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
extern "C" void isr0();extern "C" void isr6();extern "C" void isr13();extern "C" void isr14();
extern "C" void irq0();extern "C" void isr128();extern "C" void isr129();
inline void outb(u16 port,u8 value){asm volatile("outb %0,%1"::"a"(value),"Nd"(port));}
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
 set_gate(0,isr0,0x8E);set_gate(6,isr6,0x8E);set_gate(13,isr13,0x8E);set_gate(14,isr14,0x8E);
 set_gate(32,irq0,0x8E);set_gate(128,isr128,0xEE);set_gate(129,isr129,0x8E);
 TablePointer idtr={(u16)(sizeof(idt)-1u),(u32)idt};asm volatile("lidt %0"::"m"(idtr):"memory");
 remap_pic();init_pit();
}
void arch_enable_interrupts(){asm volatile("sti":::"memory");}
void arch_disable_interrupts(){asm volatile("cli":::"memory");}
void arch_set_kernel_stack(u32 top){tss.esp0=top;}
u32 arch_read_cr2(){u32 value;asm volatile("mov %%cr2,%0":"=r"(value));return value;}
extern "C" TrapFrame* interrupt_dispatch(TrapFrame* frame){
 if(!frame)return frame;
 if(frame->vector==32u){
  outb(0x20,0x20);service_timer_tick();
  if((frame->cs&3u)==3u)return process_schedule_from_interrupt(frame);
  return frame;
 }
 if(frame->vector==128u)return process_syscall(frame);
 if(frame->vector==129u)return process_schedule_from_interrupt(frame);
 if(frame->vector==0u||frame->vector==6u||frame->vector==13u||frame->vector==14u){
  if((frame->cs&3u)==3u){
   console_write("User process fault, vector ");write_decimal(frame->vector);
   if(frame->vector==14u){console_write(" at 0x");const char h[]="0123456789ABCDEF";u32 a=arch_read_cr2();
    for(i32 s=28;s>=0;s-=4)console_put_char(h[(a>>(u32)s)&15u]);}
   console_write_line("; terminating process.");return process_fault(frame);
  }
  console_write_line("KIX kernel exception; system halted.");arch_disable_interrupts();
  for(;;)asm volatile("hlt");
 }
 return frame;
}
