#include "process.hpp"
#include "console.hpp"
#include "memory.hpp"
#include "paging.hpp"
#include "kix_program.h"
#include "arch.hpp"
namespace {
const u32 MAX_PROCESSES=16u,MAX_IMAGE_PAGES=1024u,MAX_HEAP_ALLOCS=32u,PAGE_SIZE=4096u;
const u32 MAX_USER_OWNER=255u,MAX_PUTS_LENGTH=2048u;
const u32 USER_CODE_BASE=0x40000000u,USER_HEAP_BASE=0x60000000u,USER_HEAP_LIMIT=0x60400000u;
const u32 USER_API_PAGE=0x7FFFC000u,USER_STACK_PAGE0=0x7FFFE000u,USER_STACK_PAGE1=0x7FFFF000u;
const u32 USER_STACK_TOP=0x80000000u,KERNEL_STACK_PAGES=4u;
enum ProcessState{PROCESS_FREE=0,PROCESS_READY=1,PROCESS_RUNNING=2,PROCESS_BLOCKED=3,PROCESS_DEAD=4};
struct HeapAllocation{u32 base,pages;bool used;};
struct Process{
 bool used;u32 pid,parent_pid,owner;ProcessState state;char name[24];u32 exit_code,sleep_ticks;AddressSpace space;
 u32 code_frames[MAX_IMAGE_PAGES];u32 code_count;u32 api_page;u32 user_stack[2];u32 kernel_stack;
 TrapFrame* frame;u32 heap_next;HeapAllocation heap[MAX_HEAP_ALLOCS];
};
Process processes[MAX_PROCESSES];i32 current_index=-1,last_index=-1;u32 next_pid=1,next_owner=1;TrapFrame* shell_frame=0;

void zero_bytes(void* dst,u32 size){u8* p=(u8*)dst;for(u32 i=0;i<size;++i)p[i]=0;}
void copy_bytes(u8* dst,const u8* src,u32 size){for(u32 i=0;i<size;++i)dst[i]=src[i];}
void copy_name(char* dst,const char* src){
 if(!src)src="program";u32 n=0;while(*src&&n<23u)dst[n++]=*src++;dst[n]='\0';
}
void emit_stub(u8* page,u32 offset,u32 number){
 u32 p=offset;page[p++]=0x53;page[p++]=0xB8;page[p++]=(u8)number;
 page[p++]=(u8)(number>>8);page[p++]=(u8)(number>>16);page[p++]=(u8)(number>>24);
 page[p++]=0x8B;page[p++]=0x5C;page[p++]=0x24;page[p++]=0x08;
 page[p++]=0xCD;page[p++]=0x80;page[p++]=0x5B;page[p++]=0xC3;
}
void build_user_api(Process& p){
 u8* page=(u8*)p.api_page;zero_bytes(page,PAGE_SIZE);
 emit_stub(page,0x000u,2u);emit_stub(page,0x020u,3u);
 emit_stub(page,0x040u,5u);emit_stub(page,0x060u,6u);emit_stub(page,0x0A0u,4u);emit_stub(page,0x0C0u,7u);
 const u8 exit_stub[]={0xB8u,1u,0u,0u,0u,0xCDu,0x80u,0xF4u,0xEBu,0xFEu};
 copy_bytes(page+0x080u,exit_stub,sizeof(exit_stub));
 KixProgramAPI* api=(KixProgramAPI*)(page+0x100u);
 api->putc=reinterpret_cast<void(*)(char)>(USER_API_PAGE+0x000u);
 api->puts=reinterpret_cast<void(*)(const char*)>(USER_API_PAGE+0x020u);
 api->alloc=reinterpret_cast<void*(*)(unsigned int)>(USER_API_PAGE+0x040u);
 api->free=reinterpret_cast<void(*)(void*)>(USER_API_PAGE+0x060u);
 api->yield=reinterpret_cast<void(*)(void)>(USER_API_PAGE+0x0A0u);
 api->sleep=reinterpret_cast<void(*)(unsigned int)>(USER_API_PAGE+0x0C0u);
}
TrapFrame* schedule_next();
bool destroy_process(Process& p){
 if(!p.used||p.state==PROCESS_RUNNING)return false;
 const u32 owner=p.owner,kernel_stack=p.kernel_stack;
 if(p.space.directory&&paging_active_directory()==p.space.directory)paging_switch(paging_kernel_directory());
 if(!paging_destroy_address_space(&p.space))return false;
 if(owner){
  pmm_free_user_pages_by_owner(owner);
  if(pmm_user_owner_page_count(owner))return false;
 }
 if(kernel_stack&&!pmm_free_pages(kernel_stack,KERNEL_STACK_PAGES))return false;
 zero_bytes(&p,sizeof(Process));return true;
}
Process* find_pid(u32 pid){for(u32 i=0;i<MAX_PROCESSES;++i)if(processes[i].used&&processes[i].pid==pid)return &processes[i];return 0;}
u32 allocate_pid(){
 if(!next_pid)return 0;
 const u32 result=next_pid;next_pid=(next_pid==0xFFFFFFFFu)?0u:next_pid+1u;return result;
}
u32 allocate_owner(){
 for(u32 attempt=0;attempt<MAX_USER_OWNER;++attempt){
  const u32 candidate=next_owner;next_owner=(next_owner>=MAX_USER_OWNER)?1u:next_owner+1u;
  bool active=false;
  for(u32 i=0;i<MAX_PROCESSES;++i)if(processes[i].used&&processes[i].owner==candidate){active=true;break;}
  if(!active&&!pmm_user_owner_page_count(candidate))return candidate;
 }
 return 0;
}
bool process_kernel_frame_valid(const Process& p,const TrapFrame* frame){
 if(!frame||!p.kernel_stack||!pmm_range_is_allocated(p.kernel_stack,KERNEL_STACK_PAGES))return false;
 for(u32 i=0;i<KERNEL_STACK_PAGES;++i)if(pmm_page_user_owner(p.kernel_stack+i*PAGE_SIZE)!=0u)return false;
 const u32 top=p.kernel_stack+KERNEL_STACK_PAGES*PAGE_SIZE;
 return (u32)frame==top-(u32)sizeof(TrapFrame);
}
bool process_user_frame_valid(const Process& p,const TrapFrame* frame){
 if(!process_kernel_frame_valid(p,frame)||frame->cs!=0x1Bu||frame->ss!=0x23u)return false;
 if(!paging_user_access(&p.space,frame->eip))return false;
 if(frame->useresp<=USER_STACK_PAGE0||frame->useresp>USER_STACK_TOP)return false;
 return paging_user_access(&p.space,frame->useresp-1u);
}
void sanitize_user_frame(TrapFrame* frame){
 if(!frame)return;
 frame->eflags&=~((3u<<12)|(1u<<14)|(1u<<17));
 frame->eflags|=(1u<<1)|(1u<<9);
 frame->ds=frame->es=frame->fs=frame->gs=0x23u;
}
TrapFrame* schedule_or_halt(){
 TrapFrame* next=schedule_next();if(next)return next;
 arch_disable_interrupts();for(;;)asm volatile("hlt");
}
i32 find_next_ready(){
 for(u32 off=1;off<=MAX_PROCESSES;++off){
  const u32 index=(u32)(last_index+(i32)off)%MAX_PROCESSES;
  if(processes[index].used&&processes[index].state==PROCESS_READY)return(i32)index;
 }
 return -1;
}
bool has_blocked_sleep(){
 for(u32 i=0;i<MAX_PROCESSES;++i)if(processes[i].used&&processes[i].state==PROCESS_BLOCKED&&processes[i].sleep_ticks)return true;
 return false;
}
TrapFrame* schedule_next(){
 i32 selected=find_next_ready();
 while(selected<0&&shell_frame&&has_blocked_sleep()){
  asm volatile("sti; hlt; cli":::"memory");
  selected=find_next_ready();
 }
 if(selected>=0){
  Process& p=processes[(u32)selected];p.state=PROCESS_RUNNING;current_index=selected;last_index=selected;
  paging_switch(p.space.directory);arch_set_kernel_stack(p.kernel_stack+KERNEL_STACK_PAGES*PAGE_SIZE);
  return p.frame;
 }
 current_index=-1;
 if(shell_frame){
  TrapFrame* resume=shell_frame;shell_frame=0;paging_switch(paging_kernel_directory());arch_set_kernel_stack(0);return resume;
 }
 return 0;
}
u32 user_alloc(Process& p,u32 size){
 if(!size)size=1u;if(size>0x00100000u)return 0;
 const u32 pages=(size+PAGE_SIZE-1u)/PAGE_SIZE,bytes=pages*PAGE_SIZE;
 if(pages>256u||bytes>USER_HEAP_LIMIT-USER_HEAP_BASE)return 0;
 u32 slot=MAX_HEAP_ALLOCS;for(u32 i=0;i<MAX_HEAP_ALLOCS;++i)if(!p.heap[i].used){slot=i;break;}
 if(slot==MAX_HEAP_ALLOCS)return 0;
 u32 base=USER_HEAP_BASE;bool found=false;
 while(base<=USER_HEAP_LIMIT-bytes){
  bool overlap=false;u32 next=base+PAGE_SIZE;
  for(u32 i=0;i<MAX_HEAP_ALLOCS;++i)if(p.heap[i].used){
   const u32 a0=p.heap[i].base,a1=a0+p.heap[i].pages*PAGE_SIZE;
   if(base<a1&&base+bytes>a0){overlap=true;if(a1>next)next=a1;}
  }
  if(!overlap){found=true;break;}base=next;
 }
 if(!found)return 0;
 u32 mapped=0;
 for(;mapped<pages;++mapped){
  const u32 physical=pmm_alloc_user_pages(p.owner,1u);if(!physical)break;zero_bytes((void*)physical,PAGE_SIZE);
  if(!paging_map_user(&p.space,base+mapped*PAGE_SIZE,physical)){pmm_free_user_pages(physical,1u,p.owner);break;}
 }
 if(mapped!=pages){
  for(u32 i=0;i<mapped;++i){u32 physical=0;if(paging_unmap_user(&p.space,base+i*PAGE_SIZE,&physical))pmm_free_user_pages(physical,1u,p.owner);}
  return 0;
 }
 p.heap[slot].base=base;p.heap[slot].pages=pages;p.heap[slot].used=true;
 return base;
}
bool user_free(Process& p,u32 address){
 for(u32 i=0;i<MAX_HEAP_ALLOCS;++i){
  HeapAllocation& a=p.heap[i];if(!a.used||a.base!=address)continue;
  for(u32 n=0;n<a.pages;++n){
   u32 physical=0;
   if(!paging_user_query(&p.space,a.base+n*PAGE_SIZE,&physical,0)||
      (physical&(PAGE_SIZE-1u))||!pmm_page_is_user_owned(physical,p.owner))return false;
  }
  for(u32 n=0;n<a.pages;++n){
   u32 physical=0;
   if(!paging_unmap_user(&p.space,a.base+n*PAGE_SIZE,&physical)||
      !pmm_free_user_pages(physical,1u,p.owner))return false;
  }
  a.used=false;a.base=a.pages=0;return true;
 }
 return false;
}
}
void process_manager_init(){zero_bytes(processes,sizeof(processes));current_index=-1;last_index=-1;next_pid=1;next_owner=1;shell_frame=0;}

u32 process_create(const char* name,const u8* image,u32 image_size,u32 memory_size,u32 entry_offset){
 if(!image||!image_size||memory_size<image_size||memory_size>MAX_IMAGE_PAGES*PAGE_SIZE||entry_offset>=image_size)return 0;
 u32 slot=MAX_PROCESSES;for(u32 i=0;i<MAX_PROCESSES;++i)if(!processes[i].used){slot=i;break;}
 if(slot==MAX_PROCESSES)return 0;
 Process& p=processes[slot];zero_bytes(&p,sizeof(Process));
 p.owner=allocate_owner();p.pid=allocate_pid();
 if(!p.owner||!p.pid){zero_bytes(&p,sizeof(Process));return 0;}
 p.used=true;p.state=PROCESS_DEAD;p.parent_pid=(current_index>=0)?processes[(u32)current_index].pid:0;copy_name(p.name,name);p.heap_next=USER_HEAP_BASE;
 if(!paging_create_address_space(&p.space,p.owner)){destroy_process(p);return 0;}
 p.code_count=(memory_size+PAGE_SIZE-1u)/PAGE_SIZE;
 for(u32 i=0;i<p.code_count;++i){
  p.code_frames[i]=pmm_alloc_user_pages(p.owner,1u);if(!p.code_frames[i]){destroy_process(p);return 0;}
  zero_bytes((void*)p.code_frames[i],PAGE_SIZE);
  if(!paging_map_user_flags(&p.space,USER_CODE_BASE+i*PAGE_SIZE,p.code_frames[i],false)){destroy_process(p);return 0;}
 }
 for(u32 i=0;i<image_size;++i)((u8*)p.code_frames[i/PAGE_SIZE])[i%PAGE_SIZE]=image[i];

 p.api_page=pmm_alloc_user_pages(p.owner,1u);p.user_stack[0]=pmm_alloc_user_pages(p.owner,1u);p.user_stack[1]=pmm_alloc_user_pages(p.owner,1u);
 p.kernel_stack=pmm_alloc_pages(KERNEL_STACK_PAGES);
 if(!p.api_page||!p.user_stack[0]||!p.user_stack[1]||!p.kernel_stack){destroy_process(p);return 0;}
 zero_bytes((void*)p.user_stack[0],PAGE_SIZE);zero_bytes((void*)p.user_stack[1],PAGE_SIZE);
 zero_bytes((void*)p.kernel_stack,KERNEL_STACK_PAGES*PAGE_SIZE);
 if(!paging_map_user_flags(&p.space,USER_API_PAGE,p.api_page,false)||
    !paging_map_user(&p.space,USER_STACK_PAGE0,p.user_stack[0])||
    !paging_map_user(&p.space,USER_STACK_PAGE1,p.user_stack[1])){destroy_process(p);return 0;}
 build_user_api(p);
 u32* stack=(u32*)(p.user_stack[1]+PAGE_SIZE-8u);stack[0]=USER_API_PAGE+0x080u;stack[1]=USER_API_PAGE+0x100u;
 const u32 stack_top=p.kernel_stack+KERNEL_STACK_PAGES*PAGE_SIZE;
 p.frame=(TrapFrame*)(stack_top-(u32)sizeof(TrapFrame));zero_bytes(p.frame,sizeof(TrapFrame));
 p.frame->gs=p.frame->fs=p.frame->es=p.frame->ds=0x23u;
 p.frame->eip=USER_CODE_BASE+entry_offset;p.frame->cs=0x1Bu;p.frame->eflags=0x202u;
 p.frame->useresp=USER_STACK_TOP-8u;p.frame->ss=0x23u;p.state=PROCESS_READY;
 return p.pid;
}

void process_execute_all(){
 bool ready=false;for(u32 i=0;i<MAX_PROCESSES;++i)if(processes[i].used&&processes[i].state==PROCESS_READY)ready=true;
 if(!ready){console_write_line("Process manager: no ready processes.");return;}
 last_index=(i32)MAX_PROCESSES-1;
 asm volatile("int $0x81":::"memory");process_reap();
}

TrapFrame* process_schedule_from_interrupt(TrapFrame* frame){
 if(!frame)return frame;
 const u32 privilege=frame->cs&3u;
 if(privilege==0u){
  if(frame->vector==129u&&current_index<0&&!shell_frame)shell_frame=frame;
  else return frame;
 }else if(privilege==3u){
  if(current_index<0)return schedule_or_halt();
  Process& p=processes[(u32)current_index];
  if(!p.used||paging_active_directory()!=p.space.directory||
     (frame->vector!=32u&&frame->vector!=128u)||!process_user_frame_valid(p,frame)){
   if(p.used){p.frame=frame;p.state=PROCESS_DEAD;p.exit_code=0xFFFFFFFFu;}
  }else{
   sanitize_user_frame(frame);
   if(p.state==PROCESS_RUNNING){p.frame=frame;p.state=PROCESS_READY;}
   else if(frame->vector!=128u||(p.state!=PROCESS_BLOCKED&&p.state!=PROCESS_DEAD)){
    p.frame=frame;p.state=PROCESS_DEAD;p.exit_code=0xFFFFFFFFu;
   }
  }
 }else return frame;
 return schedule_or_halt();
}
TrapFrame* process_syscall(TrapFrame* frame){
 if(!frame||frame->vector!=128u||frame->cs!=0x1Bu)return frame;
 if(current_index<0)return schedule_or_halt();
 Process& p=processes[(u32)current_index];
 if(!p.used||p.state!=PROCESS_RUNNING||paging_active_directory()!=p.space.directory||
    !process_user_frame_valid(p,frame)){
  if(p.used){p.state=PROCESS_DEAD;p.exit_code=0xFFFFFFFFu;}
  return schedule_or_halt();
 }
 sanitize_user_frame(frame);
 switch(frame->eax){
  case 1u:p.frame=frame;p.exit_code=frame->ebx;p.state=PROCESS_DEAD;return process_schedule_from_interrupt(frame);
  case 2u:
   if(frame->ebx>255u){frame->eax=0xFFFFFFFFu;return frame;}
   console_put_char((char)frame->ebx);frame->eax=0;return frame;
  case 3u:{
   const u32 address=frame->ebx;bool terminated=false;char buffer[MAX_PUTS_LENGTH];
   for(u32 i=0;i<sizeof(buffer);++i){
    if(address>0xFFFFFFFFu-i)break;
    char value=0;if(!paging_copy_from_user(&p.space,&value,address+i,1u))break;
    buffer[i]=value;if(!value){terminated=true;break;}
   }
   if(terminated){console_write(buffer);frame->eax=0u;}else frame->eax=0xFFFFFFFFu;
   return frame;
  }
  case 4u:return process_schedule_from_interrupt(frame);
  case 5u:frame->eax=user_alloc(p,frame->ebx);return frame;
  case 6u:frame->eax=user_free(p,frame->ebx)?0u:0xFFFFFFFFu;return frame;
  case 7u:{
   const u32 ticks=frame->ebx;
   if(!ticks){frame->eax=0;return process_schedule_from_interrupt(frame);}
   p.frame=frame;p.sleep_ticks=ticks;p.state=PROCESS_BLOCKED;frame->eax=0;
   return process_schedule_from_interrupt(frame);
  }
  default:frame->eax=0xFFFFFFFFu;return frame;
 }
}
TrapFrame* process_fault(TrapFrame* frame){
 if(!frame||(frame->cs&3u)!=3u)return frame;
 if(current_index<0)return schedule_or_halt();
 Process& p=processes[(u32)current_index];
 if(!p.used||p.state!=PROCESS_RUNNING||paging_active_directory()!=p.space.directory||
    !process_kernel_frame_valid(p,frame)){
  if(p.used){p.state=PROCESS_DEAD;p.exit_code=0xFFFFFFFFu;}
  return schedule_or_halt();
 }
 p.frame=frame;p.state=PROCESS_DEAD;p.exit_code=0xFFFFFFFFu;
 return schedule_or_halt();
}
bool process_kill(u32 pid){Process* p=find_pid(pid);if(!p||p->state==PROCESS_RUNNING)return false;return destroy_process(*p);}
void process_list(){
 console_write_line("PID   STATE    NAME");
 for(u32 i=0;i<MAX_PROCESSES;++i){
  const Process& p=processes[i];if(!p.used)continue;
  console_put_char(' ');u32 v=p.pid;char digits[11];u32 n=0;
  do{digits[n++]=(char)('0'+v%10u);v/=10u;}while(v&&n<10u);
  while(n)console_put_char(digits[--n]);console_write("  ");
  if(p.state==PROCESS_READY)console_write("READY    ");else if(p.state==PROCESS_RUNNING)console_write("RUNNING  ");else if(p.state==PROCESS_BLOCKED)console_write("BLOCKED  ");else console_write("EXITED   ");
  console_write_line(p.name);
 }
}
void process_reap(){if(current_index>=0)return;for(u32 i=0;i<MAX_PROCESSES;++i)if(processes[i].used&&processes[i].state==PROCESS_DEAD)(void)destroy_process(processes[i]);}
bool process_self_test(){
 if(current_index>=0)return false;
 for(u32 i=0;i<MAX_PROCESSES;++i)if(processes[i].used)return false;
 u32 kernel_probe=2u;
 asm volatile("int $0x80":"+a"(kernel_probe):"b"(0x58u):"memory","cc");
 if(kernel_probe!=2u)return false;
 const u32 baseline=memory_free_pages();const u8 image[1]={0x90u};
 const u32 batch=8u,cycles=8u;u32 seen_pids[64]={0};u32 seen_count=0;
 for(u32 cycle=0;cycle<cycles;++cycle){
  u32 pids[8]={0},owners[8]={0};u32 created=0;bool identity_ok=true;
  for(;created<batch;++created){
   pids[created]=process_create("lifecycle-test",image,sizeof(image),PAGE_SIZE,0u);
   if(!pids[created])break;
   Process* p=find_pid(pids[created]);
   if(!p){identity_ok=false;++created;break;}
   owners[created]=p->owner;
   if(!owners[created]||!pmm_user_owner_page_count(owners[created]))identity_ok=false;
   for(u32 j=0;j<created;++j)if(owners[j]==owners[created])identity_ok=false;
   if(seen_count>=64u)identity_ok=false;
   else{for(u32 j=0;j<seen_count;++j)if(seen_pids[j]==pids[created])identity_ok=false;seen_pids[seen_count++]=pids[created];}
   if(!identity_ok){++created;break;}
  }
  bool clean=true;
  for(u32 i=0;i<created;++i)
   if(!process_kill(pids[i])||pmm_user_owner_page_count(owners[i])!=0u)clean=false;
  if(created!=batch||!identity_ok||!clean||memory_free_pages()!=baseline)return false;
 }
 return memory_free_pages()==baseline;
}
void process_timer_tick(){
 for(u32 i=0;i<MAX_PROCESSES;++i){
  Process& p=processes[i];if(!p.used||p.state!=PROCESS_BLOCKED||!p.sleep_ticks)continue;
  --p.sleep_ticks;if(!p.sleep_ticks)p.state=PROCESS_READY;
 }
}
u32 process_current_id(){return current_index>=0?processes[(u32)current_index].pid:0;}
