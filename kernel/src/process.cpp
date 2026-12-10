#include "process.hpp"
u32 program_spawn(const char* path);
#include "console.hpp"
#include "keyboard.hpp"
#include "filesystem.hpp"
#include "memory.hpp"
#include "paging.hpp"
#include "kix_program.h"
#include "resource.hpp"
#include "arch.hpp"
#include "ac97.hpp"
#include "service.hpp"
#include "basic.hpp"
#include "window.hpp"
namespace {
const u32 MAX_PROCESSES=16u,MAX_IMAGE_PAGES=1024u,MAX_HEAP_ALLOCS=32u,PAGE_SIZE=4096u;
const u32 MAX_PUTS_LENGTH=2048u,MAX_PROCESS_GENERATION=0x00FFFFFFu;
const u32 USER_GUI_WIDTH=320u,USER_GUI_HEIGHT=240u,USER_GUI_BYTES=USER_GUI_WIDTH*USER_GUI_HEIGHT*3u;
u8 user_gui_staging[USER_GUI_BYTES];
const u32 USER_FILE_READ_MAX=524288u,USER_FILE_WRITE_MAX=65536u;
u8 user_file_staging[USER_FILE_READ_MAX];
u8 user_file_write_staging[USER_FILE_WRITE_MAX];
const u32 USER_AUDIO_BYTES=32768u;
u8 user_audio_staging[USER_AUDIO_BYTES];
const u32 USER_IMAGE_MAX_WIDTH=512u,USER_IMAGE_MAX_HEIGHT=512u,USER_IMAGE_BYTES=USER_IMAGE_MAX_WIDTH*USER_IMAGE_MAX_HEIGHT*3u;
u8 user_image_staging[USER_IMAGE_BYTES];
const u32 USER_CODE_BASE=0x40000000u,USER_HEAP_BASE=0x60000000u,USER_HEAP_LIMIT=0x60400000u;
const u32 USER_API_PAGE=0x7FFFC000u,USER_STACK_PAGE0=0x7FFFE000u,USER_STACK_PAGE1=0x7FFFF000u;
const u32 USER_STACK_TOP=0x80000000u,KERNEL_STACK_PAGES=4u;
enum ProcessState{PROCESS_FREE=0,PROCESS_READY=1,PROCESS_RUNNING=2,PROCESS_BLOCKED=3,PROCESS_DEAD=4};
struct Process;
struct AddressSpaceResourcePayload{AddressSpace* space;u32 owner,directory;};
struct KernelStackResourcePayload{u32* address;u32 owner,base,pages;};
struct HeapAllocation{
 u32 base,pages,owner;
 bool used;
 ResourceHandle object;
 AddressSpace* space;
 Process* process;
};
struct Process{
 bool used;bool terminate_requested;u32 pid,generation,parent_pid,owner;ProcessHandle handle,parent_handle;ProcessState state;char name[24];u32 exit_code,sleep_ticks;AddressSpace space;
 u32 code_frames[MAX_IMAGE_PAGES];u32 code_count;u32 api_page;u32 user_stack[2];u32 kernel_stack;
 ResourceHandle address_space_resource,kernel_stack_resource;
 AddressSpaceResourcePayload address_space_payload;
 KernelStackResourcePayload kernel_stack_payload;
 TrapFrame* frame;u32 heap_next;HeapAllocation heap[MAX_HEAP_ALLOCS];
};
Process processes[MAX_PROCESSES];u32 slot_generations[MAX_PROCESSES];
i32 current_index=-1,last_index=-1;u32 next_pid=1;TrapFrame* shell_frame=0;

void zero_bytes(void* dst,u32 size){u8* p=(u8*)dst;for(u32 i=0;i<size;++i)p[i]=0;}
void copy_bytes(u8* dst,const u8* src,u32 size){for(u32 i=0;i<size;++i)dst[i]=src[i];}
void copy_name(char* dst,const char* src){
 if(!src)src="program";u32 n=0;while(*src&&n<23u)dst[n++]=*src++;dst[n]='\0';
}
void process_test_hex(u32 value){
 const char digits[]="0123456789ABCDEF";console_write("0x");
 for(i32 shift=28;shift>=0;shift-=4)console_put_char(digits[(value>>(u32)shift)&15u]);
}
void emit_stub(u8* page,u32 offset,u32 number){
 u32 p=offset;page[p++]=0x53;page[p++]=0xB8;page[p++]=(u8)number;
 page[p++]=(u8)(number>>8);page[p++]=(u8)(number>>16);page[p++]=(u8)(number>>24);
 page[p++]=0x8B;page[p++]=0x5C;page[p++]=0x24;page[p++]=0x08;
 page[p++]=0xCD;page[p++]=0x80;page[p++]=0x5B;page[p++]=0xC3;
}
void emit_stub2(u8* page,u32 offset,u32 number){
 u32 p=offset;page[p++]=0x53;
 page[p++]=0x8B;page[p++]=0x5C;page[p++]=0x24;page[p++]=0x08;
 page[p++]=0x8B;page[p++]=0x4C;page[p++]=0x24;page[p++]=0x0C;
 page[p++]=0xB8;page[p++]=(u8)number;page[p++]=(u8)(number>>8);
 page[p++]=(u8)(number>>16);page[p++]=(u8)(number>>24);
 page[p++]=0xCD;page[p++]=0x80;page[p++]=0x5B;page[p++]=0xC3;
}
void emit_stub3(u8* page,u32 offset,u32 number){
 u32 p=offset;page[p++]=0x53;
 page[p++]=0x8B;page[p++]=0x5C;page[p++]=0x24;page[p++]=0x08;
 page[p++]=0x8B;page[p++]=0x4C;page[p++]=0x24;page[p++]=0x0C;
 page[p++]=0x8B;page[p++]=0x54;page[p++]=0x24;page[p++]=0x10;
 page[p++]=0xB8;page[p++]=(u8)number;page[p++]=(u8)(number>>8);
 page[p++]=(u8)(number>>16);page[p++]=(u8)(number>>24);
 page[p++]=0xCD;page[p++]=0x80;page[p++]=0x5B;page[p++]=0xC3;
}
void emit_stub4(u8* page,u32 offset,u32 number){
 u32 p=offset;page[p++]=0x53;page[p++]=0x56;
 page[p++]=0x8B;page[p++]=0x5C;page[p++]=0x24;page[p++]=0x0C;
 page[p++]=0x8B;page[p++]=0x4C;page[p++]=0x24;page[p++]=0x10;
 page[p++]=0x8B;page[p++]=0x54;page[p++]=0x24;page[p++]=0x14;
 page[p++]=0x8B;page[p++]=0x74;page[p++]=0x24;page[p++]=0x18;
 page[p++]=0xB8;page[p++]=(u8)number;page[p++]=(u8)(number>>8);
 page[p++]=(u8)(number>>16);page[p++]=(u8)(number>>24);
 page[p++]=0xCD;page[p++]=0x80;page[p++]=0x5E;page[p++]=0x5B;page[p++]=0xC3;
}
void build_user_api(Process& p){
 u8* page=(u8*)p.api_page;zero_bytes(page,PAGE_SIZE);
 emit_stub(page,0x000u,2u);emit_stub(page,0x020u,3u);
 emit_stub(page,0x040u,5u);emit_stub(page,0x060u,6u);emit_stub(page,0x0A0u,4u);emit_stub(page,0x0C0u,7u);
 emit_stub(page,0x0E0u,8u);emit_stub(page,0x100u,9u);
 emit_stub2(page,0x120u,10u);emit_stub(page,0x140u,11u);
 emit_stub(page,0x160u,12u);emit_stub4(page,0x180u,13u);emit_stub(page,0x1C0u,14u);emit_stub(page,0x240u,16u);emit_stub4(page,0x260u,15u);emit_stub3(page,0x280u,17u);emit_stub4(page,0x2A0u,18u);
 emit_stub3(page,0x2C0u,19u);emit_stub(page,0x1E0u,20u);emit_stub(page,0x200u,21u);emit_stub(page,0x220u,22u);emit_stub(page,0x2E0u,23u);emit_stub(page,0x2F0u,24u);
 const u8 exit_stub[]={0xB8u,1u,0u,0u,0u,0xCDu,0x80u,0xF4u,0xEBu,0xFEu};
 copy_bytes(page+0x080u,exit_stub,sizeof(exit_stub));
 KixProgramAPI* api=(KixProgramAPI*)(page+0x400u);
 api->putc=reinterpret_cast<void(*)(char)>(USER_API_PAGE+0x000u);
 api->puts=reinterpret_cast<void(*)(const char*)>(USER_API_PAGE+0x020u);
 api->alloc=reinterpret_cast<void*(*)(unsigned int)>(USER_API_PAGE+0x040u);
 api->free=reinterpret_cast<void(*)(void*)>(USER_API_PAGE+0x060u);
 api->yield=reinterpret_cast<void(*)(void)>(USER_API_PAGE+0x0A0u);
 api->sleep=reinterpret_cast<void(*)(unsigned int)>(USER_API_PAGE+0x0C0u);
 api->get_pid=reinterpret_cast<unsigned int(*)(void)>(USER_API_PAGE+0x0E0u);
 api->get_handle=reinterpret_cast<unsigned int(*)(void)>(USER_API_PAGE+0x100u);
 api->can_access=reinterpret_cast<int(*)(unsigned int,unsigned int)>(USER_API_PAGE+0x120u);
 api->terminate=reinterpret_cast<int(*)(unsigned int)>(USER_API_PAGE+0x140u);
 api->gui_open=reinterpret_cast<unsigned int(*)(const char*)>(USER_API_PAGE+0x160u);
 api->gui_blit=reinterpret_cast<int(*)(unsigned int,const unsigned char*,unsigned int,unsigned int)>(USER_API_PAGE+0x180u);
 api->gui_close=reinterpret_cast<int(*)(unsigned int)>(USER_API_PAGE+0x1C0u);
 api->gui_poll_key=reinterpret_cast<int(*)(unsigned int)>(USER_API_PAGE+0x240u);
 api->file_read=reinterpret_cast<int(*)(const char*,unsigned char*,unsigned int,unsigned int*)>(USER_API_PAGE+0x260u);
 api->file_write=reinterpret_cast<int(*)(const char*,const unsigned char*,unsigned int)>(USER_API_PAGE+0x280u);
 api->gui_poll_mouse=reinterpret_cast<int(*)(unsigned int,unsigned int*,unsigned int*,unsigned int*)>(USER_API_PAGE+0x2A0u);
 api->file_list=reinterpret_cast<int(*)(KixFileEntry*,unsigned int,unsigned int*)>(USER_API_PAGE+0x2C0u);
 api->dir_change=reinterpret_cast<int(*)(const char*)>(USER_API_PAGE+0x1E0u);
 api->file_mkdir=reinterpret_cast<int(*)(const char*)>(USER_API_PAGE+0x200u);
 api->file_touch=reinterpret_cast<int(*)(const char*)>(USER_API_PAGE+0x220u);
 api->file_remove=reinterpret_cast<int(*)(const char*)>(USER_API_PAGE+0x2E0u);
 api->get_ticks=reinterpret_cast<unsigned int(*)(void)>(USER_API_PAGE+0x2F0u);
 emit_stub3(page,0x300u,25u);emit_stub2(page,0x320u,26u);emit_stub4(page,0x340u,27u);emit_stub(page,0x360u,28u);
 api->file_copy=reinterpret_cast<int(*)(const char*,const char*,int)>(USER_API_PAGE+0x300u);
 api->speaker_tone=reinterpret_cast<int(*)(unsigned int,unsigned int)>(USER_API_PAGE+0x320u);
 api->audio_play_pcm=reinterpret_cast<int(*)(const unsigned char*,unsigned int,unsigned int,unsigned int)>(USER_API_PAGE+0x340u);
 api->system_info=reinterpret_cast<int(*)(KixSystemInfo*)>(USER_API_PAGE+0x360u);
 emit_stub(page,0x380u,29u);emit_stub3(page,0x3A0u,30u);emit_stub(page,0x3C0u,31u);
 api->wallpaper_set_theme=reinterpret_cast<int(*)(unsigned int)>(USER_API_PAGE+0x380u);
 api->wallpaper_set_rgb24=reinterpret_cast<int(*)(const unsigned char*,unsigned int,unsigned int)>(USER_API_PAGE+0x3A0u);
 api->program_spawn=reinterpret_cast<unsigned int(*)(const char*)>(USER_API_PAGE+0x3C0u);
 emit_stub(page,0x3E0u,32u);
 api->basic_run=reinterpret_cast<int(*)(const char*)>(USER_API_PAGE+0x3E0u);
}
TrapFrame* schedule_next();
bool process_resources_valid(const Process& p){
 if(!p.used||!p.handle||p.owner!=p.handle||!p.pid||p.space.owner!=p.owner||
    !p.space.directory||!p.kernel_stack||!p.address_space_resource||!p.kernel_stack_resource)return false;
 if(p.address_space_payload.space!=&p.space||p.address_space_payload.owner!=p.owner||
    p.address_space_payload.directory!=p.space.directory||
    p.kernel_stack_payload.address!=&p.kernel_stack||p.kernel_stack_payload.owner!=p.owner||
    p.kernel_stack_payload.base!=p.kernel_stack||p.kernel_stack_payload.pages!=KERNEL_STACK_PAGES)return false;
 ResourceInfo address_info={},stack_info={};
 if(!resource_query(p.address_space_resource,p.owner,&address_info)||
    address_info.type!=RESOURCE_TYPE_ADDRESS_SPACE||address_info.payload!=&p.address_space_payload||
    address_info.size!=sizeof(p.address_space_payload)||!address_info.references)return false;
 if(!resource_query(p.kernel_stack_resource,p.owner,&stack_info)||
    stack_info.type!=RESOURCE_TYPE_KERNEL_STACK||stack_info.payload!=&p.kernel_stack_payload||
    stack_info.size!=sizeof(p.kernel_stack_payload)||!stack_info.references)return false;
 return true;
}
bool release_address_space_resource(u32 owner,void* raw,u32 size){
 if(!raw||size!=sizeof(AddressSpaceResourcePayload))return false;
 AddressSpaceResourcePayload* payload=(AddressSpaceResourcePayload*)raw;
 if(payload->owner!=owner||!payload->space||payload->space->owner!=owner||
    payload->space->directory!=payload->directory)return false;
 if(payload->space->directory&&paging_active_directory()==payload->space->directory)
  paging_switch(paging_kernel_directory());
 if(!paging_destroy_address_space(payload->space))return false;
 payload->directory=0;return true;
}
bool release_kernel_stack_resource(u32 owner,void* raw,u32 size){
 if(!raw||size!=sizeof(KernelStackResourcePayload))return false;
 KernelStackResourcePayload* payload=(KernelStackResourcePayload*)raw;
 if(payload->owner!=owner||!payload->address||payload->pages!=KERNEL_STACK_PAGES||
    *payload->address!=payload->base)return false;
 if(!payload->base)return true;
 if(!pmm_range_is_allocated(payload->base,payload->pages))return false;
 for(u32 i=0;i<payload->pages;++i)
  if(pmm_page_user_owner(payload->base+i*PAGE_SIZE)!=0u)return false;
 if(!pmm_free_pages(payload->base,payload->pages))return false;
 *payload->address=0;payload->base=0;return true;
}
bool destroy_process(Process& p){
 if(!p.used||p.state==PROCESS_RUNNING)return false;
 // Once teardown begins the process must never be scheduled again, even if a
 // Resource destructor fails and leaves cleanup pending for a later retry.
 p.state=PROCESS_DEAD;
 const u32 owner=p.owner;
 // Resource Manager unwinds these objects LIFO: user heaps first, then the
 // kernel stack, then the address space that owns the page tables.
 if(owner){arch_speaker_stop(owner);ac97_stop(owner);}
 if(owner&&!resource_release_owner(owner))return false;
 if(p.space.directory){
  if(paging_active_directory()==p.space.directory)paging_switch(paging_kernel_directory());
  if(!paging_destroy_address_space(&p.space))return false;
 }
 if(owner&&pmm_user_owner_is_registered(owner)){
  (void)pmm_free_user_pages_by_owner(owner);
  if(!pmm_user_owner_is_clean(owner))return false;
 }
 // Fallback cleanup for failures before a resource object could be created.
 if(p.kernel_stack&&!release_kernel_stack_resource(owner,&p.kernel_stack_payload,sizeof(p.kernel_stack_payload)))return false;
 zero_bytes(&p,sizeof(Process));return true;
}
bool process_identity_valid(const Process& p,u32 slot){
 if(slot>=MAX_PROCESSES||!p.used||!p.generation||!p.pid||
    p.owner!=p.handle||p.generation!=slot_generations[slot])return false;
 return (p.handle&0xFFu)==slot+1u&&(p.handle>>8)==p.generation;
}
ProcessHandle allocate_handle(u32 slot){
 if(slot>=MAX_PROCESSES||slot_generations[slot]>=MAX_PROCESS_GENERATION)return 0;
 const u32 generation=++slot_generations[slot];
 return (generation<<8)|(slot+1u);
}
Process* find_handle(ProcessHandle handle){
 const u32 encoded_slot=handle&0xFFu,generation=handle>>8;
 if(!encoded_slot||encoded_slot>MAX_PROCESSES||!generation)return 0;
 const u32 slot=encoded_slot-1u;Process& p=processes[slot];
 if(!process_identity_valid(p,slot)||p.generation!=generation||p.state==PROCESS_DEAD)return 0;
 return &p;
}
Process* find_pid(u32 pid){
 if(!pid)return 0;
 for(u32 i=0;i<MAX_PROCESSES;++i)
  if(process_identity_valid(processes[i],i)&&processes[i].pid==pid)return &processes[i];
 return 0;
}
u32 allocate_pid(){
 if(!next_pid)return 0;
 const u32 result=next_pid;next_pid=(next_pid==0xFFFFFFFFu)?0u:next_pid+1u;return result;
}
bool process_kernel_frame_valid(const Process& p,const TrapFrame* frame){
 if(!frame||!process_resources_valid(p)||
    !pmm_range_is_allocated(p.kernel_stack,KERNEL_STACK_PAGES))return false;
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
bool process_dispatch_valid(const Process& p,u32 slot){
 if(!process_identity_valid(p,slot)||p.state!=PROCESS_READY||!p.owner||!p.space.directory)return false;
 if(p.frame&&(p.frame->vector!=0u&&p.frame->vector!=32u&&p.frame->vector!=128u))return false;
 return process_user_frame_valid(p,p.frame);
}
void sanitize_user_frame(TrapFrame* frame){
 if(!frame)return;
 // Ring 3 must not return with DF set: kernel C/C++ code relies on the
 // ABI guarantee that string instructions run in the forward direction.
 // Clear IOPL, DF, NT, RF, VM and AC; force the reserved bit and IF.
 frame->eflags&=~((1u<<8)|(3u<<12)|(1u<<10)|(1u<<14)|(1u<<16)|(1u<<17)|(1u<<18)|(1u<<19)|(1u<<20));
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
  Process& p=processes[index];
  if(!p.used||p.state!=PROCESS_READY)continue;
  if(process_dispatch_valid(p,index))return(i32)index;
  p.state=PROCESS_DEAD;p.exit_code=0xFFFFFFFEu;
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
bool release_user_heap_resource(u32 owner,void* raw,u32 size){
 if(!raw||size!=sizeof(HeapAllocation))return false;
 HeapAllocation& a=*(HeapAllocation*)raw;
 if(!a.used||a.owner!=owner||!a.space||!a.process||!a.pages||a.pages>256u)return false;
 u32 physical[256];bool writable[256];
 for(u32 n=0;n<a.pages;++n){
  if(!paging_user_query(a.space,a.base+n*PAGE_SIZE,&physical[n],&writable[n])||
     (physical[n]&(PAGE_SIZE-1u))||!pmm_validate_user_pages(physical[n],1u,owner))return false;
 }
 for(u32 n=0;n<a.pages;++n){
  u32 unmapped=0;
  if(!paging_unmap_user(a.space,a.base+n*PAGE_SIZE,&unmapped)||unmapped!=physical[n]){
   bool restored=true;
   for(u32 j=0;j<=n;++j){
    if(!paging_user_access(a.space,a.base+j*PAGE_SIZE)&&
       !paging_map_user_flags(a.space,a.base+j*PAGE_SIZE,physical[j],writable[j]))restored=false;
   }
   if(!restored){a.process->state=PROCESS_DEAD;a.process->exit_code=0xFFFFFFFDu;}
   return false;
  }
 }
 if(!pmm_free_user_frames(physical,a.pages,owner)){
  bool restored=true;
  for(u32 n=0;n<a.pages;++n)
   if(!paging_map_user_flags(a.space,a.base+n*PAGE_SIZE,physical[n],writable[n]))restored=false;
  if(!restored){a.process->state=PROCESS_DEAD;a.process->exit_code=0xFFFFFFFCu;}
  return false;
 }
 a.used=false;a.base=a.pages=a.owner=0;a.object=0;a.space=0;a.process=0;
 return true;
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
  const u32 physical=pmm_alloc_user_pages(p.owner,1u);if(!physical)break;
  zero_bytes((void*)physical,PAGE_SIZE);
  if(!paging_map_user(&p.space,base+mapped*PAGE_SIZE,physical)){
   pmm_free_user_pages(physical,1u,p.owner);break;
  }
 }
 if(mapped!=pages){
  u32 frames[256];
  for(u32 i=0;i<mapped;++i)
   if(!paging_unmap_user(&p.space,base+i*PAGE_SIZE,&frames[i]))return 0;
  if(mapped&&!pmm_free_user_frames(frames,mapped,p.owner))return 0;
  return 0;
 }
 HeapAllocation& allocation=p.heap[slot];
 allocation.base=base;allocation.pages=pages;allocation.owner=p.owner;
 allocation.used=true;allocation.space=&p.space;allocation.process=&p;allocation.object=0;
 allocation.object=resource_create(p.owner,RESOURCE_TYPE_USER_HEAP,&allocation,sizeof(allocation),release_user_heap_resource);
 if(!allocation.object){
  if(!release_user_heap_resource(p.owner,&allocation,sizeof(allocation))){
   p.state=PROCESS_DEAD;p.exit_code=0xFFFFFFFBu;
  }
  return 0;
 }
 return base;
}
bool user_free(Process& p,u32 address){
 for(u32 i=0;i<MAX_HEAP_ALLOCS;++i){
  HeapAllocation& allocation=p.heap[i];
  if(!allocation.used||allocation.base!=address)continue;
  return allocation.object&&resource_release(allocation.object,p.owner);
 }
 return false;
}
}

void process_manager_init(){
 zero_bytes(processes,sizeof(processes));zero_bytes(slot_generations,sizeof(slot_generations));
 current_index=-1;last_index=-1;next_pid=1;shell_frame=0;
}

u32 process_create(const char* name,const u8* image,u32 image_size,u32 memory_size,u32 entry_offset,u32 writable_offset){
 if(!image||!image_size||memory_size<image_size||memory_size>MAX_IMAGE_PAGES*PAGE_SIZE||entry_offset>=image_size)return 0;
 if(writable_offset==0xFFFFFFFFu)writable_offset=memory_size;
 else if(writable_offset>memory_size||(writable_offset&(PAGE_SIZE-1u)))return 0;
 u32 slot=MAX_PROCESSES;
 for(u32 i=0;i<MAX_PROCESSES;++i)
  if(!processes[i].used&&slot_generations[i]<MAX_PROCESS_GENERATION){slot=i;break;}
 if(slot==MAX_PROCESSES)return 0;
 Process& p=processes[slot];zero_bytes(&p,sizeof(Process));
 p.handle=allocate_handle(slot);p.generation=p.handle>>8;
 p.owner=p.handle;p.pid=allocate_pid();
 if(!p.owner||!p.pid||!p.handle){zero_bytes(&p,sizeof(Process));return 0;}
 p.used=true;p.state=PROCESS_DEAD;
 if(current_index>=0&&current_index<(i32)MAX_PROCESSES&&
    process_identity_valid(processes[(u32)current_index],(u32)current_index)){
  p.parent_pid=processes[(u32)current_index].pid;
  p.parent_handle=processes[(u32)current_index].handle;
 }
 copy_name(p.name,name);p.heap_next=USER_HEAP_BASE;p.space.owner=p.owner;
 p.address_space_payload.space=&p.space;p.address_space_payload.owner=p.owner;
 // Register the address-space lifetime before allocating its page directory.
 p.address_space_resource=resource_create(p.owner,RESOURCE_TYPE_ADDRESS_SPACE,
      &p.address_space_payload,sizeof(p.address_space_payload),release_address_space_resource);
 if(!p.address_space_resource){destroy_process(p);return 0;}
 if(!paging_create_address_space(&p.space,p.owner)){destroy_process(p);return 0;}
 p.address_space_payload.directory=p.space.directory;
 p.code_count=(memory_size+PAGE_SIZE-1u)/PAGE_SIZE;
 for(u32 i=0;i<p.code_count;++i){
  p.code_frames[i]=pmm_alloc_user_pages(p.owner,1u);if(!p.code_frames[i]){destroy_process(p);return 0;}
  zero_bytes((void*)p.code_frames[i],PAGE_SIZE);
  const bool writable=(i*PAGE_SIZE)>=writable_offset;
  if(!paging_map_user_flags(&p.space,USER_CODE_BASE+i*PAGE_SIZE,p.code_frames[i],writable)){destroy_process(p);return 0;}
 }
 for(u32 i=0;i<image_size;++i)((u8*)p.code_frames[i/PAGE_SIZE])[i%PAGE_SIZE]=image[i];

 p.api_page=pmm_alloc_user_pages(p.owner,1u);p.user_stack[0]=pmm_alloc_user_pages(p.owner,1u);p.user_stack[1]=pmm_alloc_user_pages(p.owner,1u);
 if(!p.api_page||!p.user_stack[0]||!p.user_stack[1]){destroy_process(p);return 0;}
 // Register stack ownership before reserving its physical pages.
 p.kernel_stack_payload.address=&p.kernel_stack;p.kernel_stack_payload.owner=p.owner;
 p.kernel_stack_payload.pages=KERNEL_STACK_PAGES;
 p.kernel_stack_resource=resource_create(p.owner,RESOURCE_TYPE_KERNEL_STACK,
      &p.kernel_stack_payload,sizeof(p.kernel_stack_payload),release_kernel_stack_resource);
 if(!p.kernel_stack_resource){destroy_process(p);return 0;}
 p.kernel_stack=pmm_alloc_pages(KERNEL_STACK_PAGES);
 if(!p.kernel_stack){destroy_process(p);return 0;}
 p.kernel_stack_payload.base=p.kernel_stack;
 zero_bytes((void*)p.user_stack[0],PAGE_SIZE);zero_bytes((void*)p.user_stack[1],PAGE_SIZE);
 zero_bytes((void*)p.kernel_stack,KERNEL_STACK_PAGES*PAGE_SIZE);
 if(!paging_map_user_flags(&p.space,USER_API_PAGE,p.api_page,false)||
    !paging_map_user(&p.space,USER_STACK_PAGE0,p.user_stack[0])||
    !paging_map_user(&p.space,USER_STACK_PAGE1,p.user_stack[1])){destroy_process(p);return 0;}
 build_user_api(p);
 u32* stack=(u32*)(p.user_stack[1]+PAGE_SIZE-8u);stack[0]=USER_API_PAGE+0x080u;stack[1]=USER_API_PAGE+0x400u;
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
  if(current_index<0||current_index>=(i32)MAX_PROCESSES)return schedule_or_halt();
  Process& p=processes[(u32)current_index];
  if(!process_identity_valid(p,(u32)current_index)||paging_active_directory()!=p.space.directory||
     (frame->vector!=32u&&frame->vector!=128u)||!process_user_frame_valid(p,frame)){
   if(p.used){p.frame=frame;p.state=PROCESS_DEAD;p.exit_code=0xFFFFFFFFu;}
  }else{
   sanitize_user_frame(frame);
   // A window close may request termination while another user thread is
   // executing. Honour it on any interrupt, including the preemption timer,
   // so a program that never polls its keyboard cannot remain orphaned.
   if(p.terminate_requested){
    p.frame=frame;p.state=PROCESS_DEAD;p.exit_code=0u;
   }else if(p.state==PROCESS_RUNNING){p.frame=frame;p.state=PROCESS_READY;}
   else if(frame->vector!=128u||(p.state!=PROCESS_BLOCKED&&p.state!=PROCESS_DEAD)){
    p.frame=frame;p.state=PROCESS_DEAD;p.exit_code=0xFFFFFFFFu;
   }
  }
 }else return frame;
 return schedule_or_halt();
}
TrapFrame* process_syscall(TrapFrame* frame){
 if(!frame||frame->vector!=128u||frame->cs!=0x1Bu)return frame;
 if(current_index<0||current_index>=(i32)MAX_PROCESSES)return schedule_or_halt();
 Process& p=processes[(u32)current_index];
 if(!process_identity_valid(p,(u32)current_index)||p.state!=PROCESS_RUNNING||paging_active_directory()!=p.space.directory||
    !process_user_frame_valid(p,frame)){
  if(p.used){p.state=PROCESS_DEAD;p.exit_code=0xFFFFFFFFu;}
  return schedule_or_halt();
 }
 sanitize_user_frame(frame);
 // Also honour window-close requests at the next system-call boundary.
 if(p.terminate_requested){
  p.frame=frame;p.exit_code=0u;p.state=PROCESS_DEAD;
  return process_schedule_from_interrupt(frame);
 }
 switch(frame->eax){
  case 1u:arch_speaker_stop(p.owner);ac97_stop(p.owner);p.frame=frame;p.exit_code=frame->ebx;p.state=PROCESS_DEAD;return process_schedule_from_interrupt(frame);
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
  case 6u:
   if(user_free(p,frame->ebx)){frame->eax=0;return frame;}
   if(p.state==PROCESS_DEAD)return process_schedule_from_interrupt(frame);
   frame->eax=0xFFFFFFFFu;return frame;
  case 7u:{
   const u32 ticks=frame->ebx;
   if(!ticks){frame->eax=0;return process_schedule_from_interrupt(frame);}
   p.frame=frame;p.sleep_ticks=ticks;p.state=PROCESS_BLOCKED;frame->eax=0;
   return process_schedule_from_interrupt(frame);
  }
  case 8u:frame->eax=p.pid;return frame;
  case 9u:frame->eax=p.handle;return frame;
  case 10u:frame->eax=process_access_allowed(p.handle,frame->ebx,frame->ecx)?1u:0u;return frame;
  case 11u:frame->eax=process_terminate_handle(p.handle,frame->ebx)?0u:0xFFFFFFFFu;return frame;
  case 12u:{
   char title[48];bool terminated=false;
   for(u32 i=0;i<sizeof(title);++i){
    if(frame->ebx>0xFFFFFFFFu-i)break;
    char value=0;
    if(!paging_copy_from_user(&p.space,&value,frame->ebx+i,1u))break;
    title[i]=value;
    if(!value){terminated=true;break;}
   }
   if(!terminated||!title[0]){frame->eax=0xFFFFFFFFu;return frame;}
   frame->eax=window_user_create(p.handle,title);return frame;
  }
  case 13u:{
   const u32 width=frame->edx,height=frame->esi;
   if(frame->ebx!=p.handle||!width||!height||width>USER_GUI_WIDTH||height>USER_GUI_HEIGHT||
      !paging_copy_from_user(&p.space,user_gui_staging,frame->ecx,width*height*3u)){
    frame->eax=0xFFFFFFFFu;return frame;
   }
   frame->eax=window_user_blit(p.handle,user_gui_staging,width,height)?0u:0xFFFFFFFFu;
   return frame;
  }
  case 14u:
   if(frame->ebx!=p.handle){frame->eax=0xFFFFFFFFu;return frame;}
   frame->eax=window_user_close(p.handle)?0u:0xFFFFFFFFu;return frame;
  case 15u:{
   char path[64];bool terminated=false;
   const u32 path_address=frame->ebx;
   const u32 output_address=frame->ecx;
   const u32 capacity=frame->edx;
   const u32 length_address=frame->esi;
   if(!capacity||capacity>USER_FILE_READ_MAX||!path_address||!output_address||!length_address||
      !paging_user_range(&p.space,output_address,capacity)||
      !paging_user_range(&p.space,length_address,sizeof(u32))){
    frame->eax=0xFFFFFFFFu;return frame;
   }
   for(u32 i=0;i<sizeof(path);++i){
    if(path_address>0xFFFFFFFFu-i)break;
    char value=0;
    if(!paging_copy_from_user(&p.space,&value,path_address+i,1u))break;
    path[i]=value;
    if(!value){terminated=true;break;}
   }
   if(!terminated||!path[0]){frame->eax=0xFFFFFFFFu;return frame;}
   u32 length=0;
   if(!filesystem_ready()||
      !filesystem_read_file(path,(char*)user_file_staging,capacity,&length)||
      length>capacity||
      !paging_copy_to_user(&p.space,output_address,user_file_staging,length)||
      !paging_copy_to_user(&p.space,length_address,&length,sizeof(length))){
    frame->eax=0xFFFFFFFFu;return frame;
   }
   frame->eax=0u;return frame;
  }
  case 16u:{
   if(frame->ebx!=p.handle){frame->eax=0xFFFFFFFFu;return frame;}
   if(window_user_is_focused(p.handle)){
    const int key=keyboard_poll_key();
    if(key>=0)(void)window_user_push_key(p.handle,key);
   }
   if(p.terminate_requested){
    p.frame=frame;p.exit_code=0u;p.state=PROCESS_DEAD;
    return process_schedule_from_interrupt(frame);
   }
   frame->eax=(u32)window_user_poll_key(p.handle);return frame;
  }
  case 17u:{
   char path[13];bool terminated=false;
   const u32 path_address=frame->ebx,data_address=frame->ecx,length=frame->edx;
   if(length>USER_FILE_WRITE_MAX||!path_address||
      (length&&(!data_address||!paging_user_range(&p.space,data_address,length)))){
    frame->eax=0xFFFFFFFFu;return frame;
   }
   for(u32 i=0;i<sizeof(path);++i){
    if(path_address>0xFFFFFFFFu-i)break;
    char value=0;
    if(!paging_copy_from_user(&p.space,&value,path_address+i,1u))break;
    path[i]=value;
    if(!value){terminated=true;break;}
   }
   if(!terminated||!path[0]){frame->eax=0xFFFFFFFFu;return frame;}
   u32 path_length=0,dot=13u,base_length=0,extension_length=0;
   while(path_length<sizeof(path)&&path[path_length]){
    if(path[path_length]=='.'){if(dot!=13u){frame->eax=0xFFFFFFFFu;return frame;}dot=path_length;}
    ++path_length;
   }
   base_length=dot==13u?path_length:dot;extension_length=dot==13u?0u:path_length-dot-1u;
   if(!path_length||path_length>12u||!base_length||base_length>8u||extension_length>3u||path[0]=='.'||path[path_length-1u]=='.'){frame->eax=0xFFFFFFFFu;return frame;}
   for(u32 i=0;i<path_length;++i){const char ch=path[i];if(ch=='.')continue;
    if(!((ch>='A'&&ch<='Z')||(ch>='a'&&ch<='z')||(ch>='0'&&ch<='9')||ch=='_'||ch=='-')){frame->eax=0xFFFFFFFFu;return frame;}
   }
   if((length&&!paging_copy_from_user(&p.space,user_file_write_staging,data_address,length))||
      !filesystem_ready()||
      !filesystem_write_file(path,(const char*)user_file_write_staging,length)){
    frame->eax=0xFFFFFFFFu;return frame;
   }
   frame->eax=0u;return frame;
  }
  case 18u:{
   if(frame->ebx!=p.handle||!frame->ecx||!frame->edx||!frame->esi||
      !paging_user_range(&p.space,frame->ecx,sizeof(u32))||!paging_user_range(&p.space,frame->edx,sizeof(u32))||!paging_user_range(&p.space,frame->esi,sizeof(u32))){frame->eax=0xFFFFFFFFu;return frame;}
   u32 x=0xFFFFFFFFu,y=0xFFFFFFFFu,buttons=0u;
   if(!window_user_poll_mouse(p.handle,&x,&y,&buttons)||!paging_copy_to_user(&p.space,frame->ecx,&x,sizeof(x))||!paging_copy_to_user(&p.space,frame->edx,&y,sizeof(y))||!paging_copy_to_user(&p.space,frame->esi,&buttons,sizeof(buttons))){frame->eax=0xFFFFFFFFu;return frame;}
   frame->eax=0u;return frame;
  }
  case 19u:{
   const u32 output=frame->ebx,capacity=frame->ecx,count_address=frame->edx;
   if(capacity>64u||!count_address||!paging_user_range(&p.space,count_address,sizeof(u32))||
      (capacity&&(!output||!paging_user_range(&p.space,output,capacity*24u)))){frame->eax=0xFFFFFFFFu;return frame;}
   FilesystemEntry entries[64]={};u32 count=filesystem_ready()?filesystem_list_entries(entries,capacity):0u;
   for(u32 i=0;i<count;++i){
    u8 item[24]={};for(u32 n=0;n<13u;++n)item[n]=(u8)entries[i].name[n];
    item[16]=(u8)entries[i].size;item[17]=(u8)(entries[i].size>>8);item[18]=(u8)(entries[i].size>>16);item[19]=(u8)(entries[i].size>>24);item[20]=entries[i].is_directory?1u:0u;
    if(!paging_copy_to_user(&p.space,output+i*24u,item,sizeof(item))){frame->eax=0xFFFFFFFFu;return frame;}
   }
   if(!paging_copy_to_user(&p.space,count_address,&count,sizeof(count))){frame->eax=0xFFFFFFFFu;return frame;}
   frame->eax=0u;return frame;
  }
  case 20u:case 21u:case 22u:case 23u:{
   char path[64];bool terminated=false;if(!frame->ebx){frame->eax=0xFFFFFFFFu;return frame;}
   for(u32 i=0;i<sizeof(path);++i){char value=0;if(frame->ebx>0xFFFFFFFFu-i||!paging_copy_from_user(&p.space,&value,frame->ebx+i,1u))break;path[i]=value;if(!value){terminated=true;break;}}
   if(!terminated||!path[0]||!filesystem_ready()){frame->eax=0xFFFFFFFFu;return frame;}
   bool ok=false;if(frame->eax==20u)ok=filesystem_change_directory(path);else if(frame->eax==21u)ok=filesystem_make_directory(path);else if(frame->eax==22u)ok=filesystem_touch(path);else ok=filesystem_remove(path);
   frame->eax=ok?0u:0xFFFFFFFFu;return frame;
  }
  case 24u:frame->eax=service_uptime_ticks();return frame;
  case 25u:{
   char source[13]={0},destination[13]={0};u32 sl=0,dl=0;const u32 move_source=frame->edx;
   if(move_source>1u||!frame->ebx||!frame->ecx||!filesystem_ready()){frame->eax=0xFFFFFFFFu;return frame;}
   for(u32 i=0;i<13u;++i){char v=0;if(frame->ebx>0xFFFFFFFFu-i||!paging_copy_from_user(&p.space,&v,frame->ebx+i,1u))break;source[i]=v;if(!v){sl=i;break;}}
   for(u32 i=0;i<13u;++i){char v=0;if(frame->ecx>0xFFFFFFFFu-i||!paging_copy_from_user(&p.space,&v,frame->ecx+i,1u))break;destination[i]=v;if(!v){dl=i;break;}}
   const auto valid_name=[](const char* n,u32 length)->bool{
    if(!length||length>12u||n[0]=='.'||n[length-1u]=='.')return false;u32 dot=13u;
    for(u32 i=0;i<length;++i){const char c=n[i];if(c=='.'){if(dot!=13u)return false;dot=i;continue;}
     if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return false;}
    const u32 base=dot==13u?length:dot,ext=dot==13u?0u:length-dot-1u;return base>=1u&&base<=8u&&ext<=3u;
   };
   if(!sl||!dl||!valid_name(source,sl)||!valid_name(destination,dl)){frame->eax=0xFFFFFFFFu;return frame;}
   bool same=sl==dl;for(u32 i=0;i<sl&&same;++i){char a=source[i],b=destination[i];if(a>='a'&&a<='z')a=(char)(a-'a'+'A');if(b>='a'&&b<='z')b=(char)(b-'a'+'A');if(a!=b)same=false;}
   u32 size=0,actual=0;if(same||!filesystem_file_size(source,&size)||size>USER_FILE_WRITE_MAX||filesystem_file_exists(destination)){frame->eax=0xFFFFFFFFu;return frame;}
   if(size){if(!filesystem_read_file(source,(char*)user_file_staging,size+1u,&actual)||actual!=size){frame->eax=0xFFFFFFFFu;return frame;}
    if(!filesystem_write_file(destination,(const char*)user_file_staging,size)){(void)filesystem_remove(destination);frame->eax=0xFFFFFFFFu;return frame;}
   }else if(!filesystem_touch(destination)){frame->eax=0xFFFFFFFFu;return frame;}
   if(move_source&&!filesystem_remove(source)){(void)filesystem_remove(destination);frame->eax=0xFFFFFFFFu;return frame;}
   frame->eax=0u;return frame;
  }
  case 26u:{if(!frame->ebx&&!frame->ecx){arch_speaker_stop(p.owner);frame->eax=0u;return frame;}frame->eax=arch_speaker_tone(p.owner,frame->ebx,frame->ecx)?0u:0xFFFFFFFFu;return frame;}
  case 27u:{
   const u32 bytes=frame->ecx,rate=frame->edx,channels=frame->esi;
   if(!frame->ebx||!bytes||bytes>USER_AUDIO_BYTES||rate<8000u||rate>48000u||channels!=2u||(bytes&3u)||
      !paging_copy_from_user(&p.space,user_audio_staging,frame->ebx,bytes)){frame->eax=0xFFFFFFFFu;return frame;}
   frame->eax=ac97_play_pcm(p.owner,user_audio_staging,bytes,rate,channels)?0u:0xFFFFFFFFu;return frame;
  }
  case 28u:{
   if(!frame->ebx||!paging_user_range(&p.space,frame->ebx,sizeof(KixSystemInfo))){frame->eax=0xFFFFFFFFu;return frame;}
   KixSystemInfo info={};
   info.total_pages=memory_total_pages();info.free_pages=memory_free_pages();
   info.used_pages=memory_used_pages();info.heap_reserved_bytes=memory_heap_reserved_bytes();
   info.heap_used_bytes=memory_heap_used_bytes();info.uptime_ticks=service_uptime_ticks();
   for(u32 i=0;i<MAX_PROCESSES;++i){
    const Process& item=processes[i];if(!item.used||info.process_count>=KIX_SYSTEM_MAX_PROCESSES)continue;
    KixProcessInfo& out=info.processes[info.process_count++];
    out.pid=item.pid;out.handle=item.handle;out.state=(u32)item.state;
    out.memory_pages=pmm_user_owner_page_count(item.owner);
    for(u32 n=0;n<sizeof(out.name)-1u&&item.name[n];++n)out.name[n]=item.name[n];
   }
   if(!paging_copy_to_user(&p.space,frame->ebx,&info,sizeof(info))){frame->eax=0xFFFFFFFFu;return frame;}
   frame->eax=0u;return frame;
  }
  case 29u:{
   if(frame->ebx>=12u||!console_gui_available()){frame->eax=0xFFFFFFFFu;return frame;}
   console_gui_set_wallpaper_theme(frame->ebx);frame->eax=0u;return frame;
  }
  case 31u:{
   char path[13]={0};bool terminated=false;u32 length=0,dot=13u;
   if(!frame->ebx||!filesystem_ready()){frame->eax=0xFFFFFFFFu;return frame;}
   for(u32 i=0;i<sizeof(path);++i){
    char value=0;
    if(frame->ebx>0xFFFFFFFFu-i||!paging_copy_from_user(&p.space,&value,frame->ebx+i,1u))break;
    path[i]=value;
    if(!value){terminated=true;length=i;break;}
   }
   if(!terminated||!length||length>12u||path[0]=='.'||path[length-1u]=='.'){
    frame->eax=0xFFFFFFFFu;return frame;
   }
   for(u32 i=0;i<length;++i){
    const char c=path[i];
    if(c=='.'){if(dot!=13u){frame->eax=0xFFFFFFFFu;return frame;}dot=i;continue;}
    if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-')){
     frame->eax=0xFFFFFFFFu;return frame;
    }
   }
   const u32 base=dot==13u?length:dot,extension=dot==13u?0u:length-dot-1u;
   if(!base||base>8u||extension>3u){frame->eax=0xFFFFFFFFu;return frame;}
   frame->eax=program_spawn(path);
   return frame;
  }
  case 30u:{
   const u32 width=frame->ecx,height=frame->edx;
   if(!frame->ebx||!width||!height||width>USER_IMAGE_MAX_WIDTH||height>USER_IMAGE_MAX_HEIGHT||
      !console_gui_available()||!paging_copy_from_user(&p.space,user_image_staging,frame->ebx,width*height*3u)){
    frame->eax=0xFFFFFFFFu;return frame;
   }
   console_gui_set_wallpaper_image(user_image_staging,width,height);frame->eax=0u;return frame;
  }
  case 32u:{
   char path[13]={0};bool terminated=false;u32 length=0,dot=13u;
   if(!frame->ebx||!filesystem_ready()){frame->eax=0xFFFFFFFFu;return frame;}
   for(u32 i=0;i<sizeof(path);++i){
    char value=0;if(frame->ebx>0xFFFFFFFFu-i||!paging_copy_from_user(&p.space,&value,frame->ebx+i,1u))break;
    path[i]=value;if(!value){terminated=true;length=i;break;}
   }
   if(!terminated||!length||length>12u||path[0]=='.'||path[length-1u]=='.'){frame->eax=0xFFFFFFFFu;return frame;}
   for(u32 i=0;i<length;++i){
    char c=path[i];if(c>='a'&&c<='z')c=(char)(c-'a'+'A');
    if(c=='.'){if(dot!=13u){frame->eax=0xFFFFFFFFu;return frame;}dot=i;continue;}
    if(!((c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-')){frame->eax=0xFFFFFFFFu;return frame;}
   }
   if(dot==13u||dot==0u||dot>8u||length-dot-1u!=3u){frame->eax=0xFFFFFFFFu;return frame;}
   char a=path[dot+1u],b=path[dot+2u],c=path[dot+3u];
   if(a>='a'&&a<='z')a=(char)(a-'a'+'A');if(b>='a'&&b<='z')b=(char)(b-'a'+'A');if(c>='a'&&c<='z')c=(char)(c-'a'+'A');
   if(a!='B'||b!='A'||c!='S'){frame->eax=0xFFFFFFFFu;return frame;}
   basic_run(path);frame->eax=0u;return frame;
  }
  default:frame->eax=0xFFFFFFFFu;return frame;
 }
}
TrapFrame* process_fault(TrapFrame* frame){
 if(!frame||(frame->cs&3u)!=3u)return frame;
 if(current_index<0||current_index>=(i32)MAX_PROCESSES)return schedule_or_halt();
 Process& p=processes[(u32)current_index];
 if(!process_identity_valid(p,(u32)current_index)||p.state!=PROCESS_RUNNING||paging_active_directory()!=p.space.directory||
    !process_kernel_frame_valid(p,frame)){
  if(p.used){p.state=PROCESS_DEAD;p.exit_code=0xFFFFFFFFu;}
  return schedule_or_halt();
 }
 arch_speaker_stop(p.owner);ac97_stop(p.owner);p.frame=frame;p.state=PROCESS_DEAD;p.exit_code=0xFFFFFFFFu;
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
u32 process_count(){
 u32 count=0;
 for(u32 i=0;i<MAX_PROCESSES;++i)if(processes[i].used)++count;
 return count;
}
bool process_get_info(u32 index,ProcessInfo* output){
 if(!output)return false;
 u32 current=0;
 for(u32 i=0;i<MAX_PROCESSES;++i){
  const Process& p=processes[i];
  if(!p.used)continue;
  if(current++!=index)continue;
  output->pid=p.pid;
  output->state=(u32)p.state;
  for(u32 n=0;n<sizeof(output->name)-1u;++n){
   output->name[n]=p.name[n];
   if(!p.name[n])return true;
  }
  output->name[sizeof(output->name)-1u]='\0';
  return true;
 }
 return false;
}
void process_reap(){if(current_index>=0)return;for(u32 i=0;i<MAX_PROCESSES;++i)if(processes[i].used&&processes[i].state==PROCESS_DEAD)(void)destroy_process(processes[i]);}
bool process_self_test(){
 if(current_index>=0)return false;
 {
  TrapFrame untrusted={};
  const u32 forbidden=(1u<<8)|(3u<<12)|(1u<<10)|(1u<<14)|(1u<<16)|(1u<<17)|(1u<<18)|(1u<<19)|(1u<<20);
  untrusted.eflags=forbidden;
  sanitize_user_frame(&untrusted);
  if((untrusted.eflags&forbidden)||!(untrusted.eflags&(1u<<9))||
     !(untrusted.eflags&(1u<<1))||untrusted.ds!=0x23u||
     untrusted.es!=0x23u||untrusted.fs!=0x23u||untrusted.gs!=0x23u)return false;
 }
 for(u32 i=0;i<MAX_PROCESSES;++i)if(processes[i].used)return false;
 u32 kernel_probe=2u;
 asm volatile("int $0x80":"+a"(kernel_probe):"b"(0x58u):"memory","cc");
 if(kernel_probe!=2u)return false;
 const u32 baseline=memory_free_pages(),resource_baseline=resource_active_count();const u8 image[1]={0x90u};
 // Inject failure at each allocation stage during process construction and
 // verify that all acquired resources return to their original state.
 for(u32 fail_after=0;fail_after<8u;++fail_after){
  pmm_test_inject_failure(PMM_FAULT_ALLOC,fail_after);
  const u32 failed_pid=process_create("allocation-fault",image,sizeof(image),PAGE_SIZE,0u);
  pmm_test_clear_failures();
  if(failed_pid||memory_free_pages()!=baseline||resource_active_count()!=resource_baseline)return false;
 }
 for(u32 fail_after=0;fail_after<2u;++fail_after){
  resource_test_inject_failure(RESOURCE_FAULT_CREATE,fail_after);
  const u32 failed_pid=process_create("resource-create-fault",image,sizeof(image),PAGE_SIZE,0u);
  resource_test_clear_failures();
  if(failed_pid||memory_free_pages()!=baseline||resource_active_count()!=resource_baseline){
   console_write_line("PROCTEST_DETAIL: Resource Object creation rollback leaked state.");
   return false;
  }
 }
 {
  const u32 pid=process_create("owner-release-fault",image,sizeof(image),PAGE_SIZE,0u);
  if(!pid)return false;
  resource_test_inject_failure(RESOURCE_FAULT_OWNER_RELEASE,0u);
  const bool first_kill=process_kill(pid);
  resource_test_clear_failures();
  if(first_kill||!process_kill(pid)||memory_free_pages()!=baseline||
     resource_active_count()!=resource_baseline){
   console_write_line("PROCTEST_DETAIL: owner-release failure recovery failed.");
   return false;
  }
 }
 {
  const u32 pid=process_create("stack-release-fault",image,sizeof(image),PAGE_SIZE,0u);
  if(!pid)return false;
  pmm_test_inject_failure(PMM_FAULT_FREE,0u);
  const bool first_kill=process_kill(pid);
  pmm_test_clear_failures();
  if(first_kill||!process_kill(pid)||memory_free_pages()!=baseline||
     resource_active_count()!=resource_baseline){
   console_write_line("PROCTEST_DETAIL: Kernel Stack release recovery failed.");
   return false;
  }
 }
 {
  const u32 pid=process_create("directory-release-fault",image,sizeof(image),PAGE_SIZE,0u);
  if(!pid)return false;
  pmm_test_inject_failure(PMM_FAULT_FREE,1u);
  const bool first_kill=process_kill(pid);
  pmm_test_clear_failures();
  if(first_kill||!process_kill(pid)||memory_free_pages()!=baseline||
     resource_active_count()!=resource_baseline){
   console_write_line("PROCTEST_DETAIL: Page Directory release recovery failed.");
   return false;
  }
 }
 const u32 batch=8u,cycles=256u;
 ProcessHandle previous_handles[8]={0};u32 previous_pids[8]={0},previous_frames[8]={0};
 for(u32 cycle=0;cycle<cycles;++cycle){
  u32 pids[8]={0},owners[8]={0},owned_frames[8]={0};
  u32 kernel_stacks[8]={0},directories[8]={0},code_tables[8]={0},stack_tables[8]={0};
  ProcessHandle handles[8]={0};
  u32 created=0;bool identity_ok=true;
  for(;created<batch;++created){
   pids[created]=process_create("identity-stress",image,sizeof(image),PAGE_SIZE,0u);
   if(!pids[created])break;
   Process* p=find_pid(pids[created]);
   if(!p){identity_ok=false;continue;}
   handles[created]=p->handle;owners[created]=p->owner;owned_frames[created]=p->api_page;
   kernel_stacks[created]=p->kernel_stack;directories[created]=p->space.directory;
   code_tables[created]=p->space.tables[0];stack_tables[created]=p->space.tables[255];
   if(!process_handle_is_valid(handles[created])||!owners[created]||!owned_frames[created]||
      owners[created]!=handles[created]||!pmm_user_owner_is_registered(handles[created])||
      !pmm_user_owner_page_count(owners[created])){identity_ok=false;console_write_line("PROCTEST_DETAIL: process identity or owner registration failed.");}
   if(resource_active_count()!=resource_baseline+2u*(created+1u)+(created?1u:0u)){
    identity_ok=false;console_write_line("PROCTEST_DETAIL: process resource count after creation is wrong.");
   }
   if(!process_resources_valid(*p)){
    identity_ok=false;console_write_line("PROCTEST_DETAIL: kernel stack or address-space resource handle is invalid.");
   }
   if(created==0u){
    const ResourceHandle saved_space=p->address_space_resource;
    p->address_space_resource^=0x100u;
    if(process_resources_valid(*p)){identity_ok=false;console_write_line("PROCTEST_DETAIL: stale address-space resource handle was accepted.");}
    p->address_space_resource=saved_space;
    const ResourceHandle saved_stack=p->kernel_stack_resource;
    p->kernel_stack_resource^=0x100u;
    if(process_resources_valid(*p)){identity_ok=false;console_write_line("PROCTEST_DETAIL: stale kernel-stack resource handle was accepted.");}
    p->kernel_stack_resource=saved_stack;
    const u32 saved_directory=p->address_space_payload.directory;
    p->address_space_payload.directory^=PAGE_SIZE;
    if(process_resources_valid(*p)){identity_ok=false;console_write_line("PROCTEST_DETAIL: modified page-directory snapshot was accepted.");}
    p->address_space_payload.directory=saved_directory;
    const u32 saved_stack_base=p->kernel_stack_payload.base;
    p->kernel_stack_payload.base^=PAGE_SIZE;
    if(process_resources_valid(*p)){identity_ok=false;console_write_line("PROCTEST_DETAIL: modified kernel-stack snapshot was accepted.");}
    p->kernel_stack_payload.base=saved_stack_base;
    u32* saved_stack_pointer=p->kernel_stack_payload.address;
    p->kernel_stack_payload.address=0;
    if(process_resources_valid(*p)){identity_ok=false;console_write_line("PROCTEST_DETAIL: null kernel-stack payload pointer was accepted.");}
    p->kernel_stack_payload.address=saved_stack_pointer;
    const u32 saved_directory_address=p->space.directory;
    p->space.directory^=PAGE_SIZE;
    if(resource_release(p->address_space_resource,p->owner)||
       !pmm_page_is_allocated(saved_directory_address)){
     identity_ok=false;console_write_line("PROCTEST_DETAIL: address-space destructor accepted a tampered directory.");
    }
    p->space.directory=saved_directory_address;
    if(!process_resources_valid(*p)){
     identity_ok=false;console_write_line("PROCTEST_DETAIL: address-space resource did not recover after rejected destruction.");
    }
    const u32 saved_stack_address=p->kernel_stack;
    p->kernel_stack^=PAGE_SIZE;
    if(resource_release(p->kernel_stack_resource,p->owner)||
       !pmm_range_is_allocated(saved_stack_address,KERNEL_STACK_PAGES)){
     identity_ok=false;console_write_line("PROCTEST_DETAIL: kernel-stack destructor accepted a tampered base.");
    }
    p->kernel_stack=saved_stack_address;
    if(!process_resources_valid(*p)){
     identity_ok=false;console_write_line("PROCTEST_DETAIL: kernel-stack resource did not recover after rejected destruction.");
    }
    const u32 heap_object=user_alloc(*p,PAGE_SIZE+64u);
    if(!heap_object){identity_ok=false;console_write_line("PROCTEST_DETAIL: first process heap allocation failed.");}
    if(resource_active_count()!=resource_baseline+3u){identity_ok=false;console_write_line("PROCTEST_DETAIL: heap Resource Object count is wrong.");}
   }
   if(previous_handles[created]&&
      (handles[created]==previous_handles[created]||process_handle_is_valid(previous_handles[created])||
       pmm_user_owner_is_registered(previous_handles[created])||
       pmm_user_owner_is_clean(previous_handles[created])||
       pmm_free_user_pages(previous_frames[created],1u,previous_handles[created])))identity_ok=false;
   if(previous_pids[created]&&
      (pids[created]<=previous_pids[created]||process_kill(previous_pids[created])))identity_ok=false;
   for(u32 j=0;j<created;++j)if(owners[j]==owners[created])identity_ok=false;
  }
  bool child_terminated=false;
  if(created==batch&&handles[0]&&handles[1]&&handles[2]){
   Process* parent=find_handle(handles[0]);Process* child=find_handle(handles[1]);
   Process* unrelated=find_handle(handles[2]);
   if(parent&&child&&unrelated){
    child->parent_handle=parent->handle;child->parent_pid=parent->pid;
    if(!process_access_allowed(parent->handle,parent->handle,PROCESS_ACCESS_QUERY)||
       process_access_allowed(parent->handle,parent->handle,PROCESS_ACCESS_TERMINATE)||
       !process_access_allowed(parent->handle,child->handle,PROCESS_ACCESS_QUERY)||
       !process_access_allowed(parent->handle,child->handle,PROCESS_ACCESS_QUERY|PROCESS_ACCESS_TERMINATE)||
       process_access_allowed(unrelated->handle,child->handle,PROCESS_ACCESS_QUERY)||
       process_access_allowed(child->handle,parent->handle,PROCESS_ACCESS_QUERY)||
       process_terminate_handle(unrelated->handle,child->handle)){
     identity_ok=false;console_write_line("PROCTEST_DETAIL: process access-rights matrix failed.");
    }
    child_terminated=process_terminate_handle(parent->handle,child->handle);
    if(!child_terminated||process_handle_is_valid(handles[1])||process_kill(pids[1])){
     identity_ok=false;console_write_line("PROCTEST_DETAIL: direct-child termination or stale handle check failed.");
    }
   }else{identity_ok=false;console_write_line("PROCTEST_DETAIL: parent/child process lookup failed.");}
  }else{identity_ok=false;console_write_line("PROCTEST_DETAIL: batch did not contain enough processes.");}
  bool clean=true;
  for(u32 i=0;i<created;++i){
   if(handles[i])previous_handles[i]=handles[i];
   if(pids[i])previous_pids[i]=pids[i];
   if(owned_frames[i])previous_frames[i]=owned_frames[i];
   if(i==1u&&child_terminated){
    if(process_kill(pids[i])){clean=false;console_write_line("PROCTEST_DETAIL: terminated child PID remained killable.");}
   }else if(pids[i]&&!process_kill(pids[i])){clean=false;console_write_line("PROCTEST_DETAIL: process teardown callback failed.");}
   if(handles[i]&&process_handle_is_valid(handles[i])){clean=false;console_write_line("PROCTEST_DETAIL: stale process handle remained valid.");}
   if(owners[i]&&!pmm_user_owner_is_clean(owners[i])){clean=false;console_write_line("PROCTEST_DETAIL: PMM still tracks pages owned by a dead process.");}
  }
  if(created!=batch||!identity_ok||!clean){
   if(created!=batch)console_write_line("PROCTEST_DETAIL: fewer than eight processes were created.");
   console_write_line("PROCTEST: identity, permissions, or resource teardown invariant failed.");
   return false;
  }
  if(memory_free_pages()!=baseline){
   console_write_line("PROCTEST: physical pages were not fully reclaimed.");
   console_write("PROCTEST_DETAIL: free pages baseline/current=");
   process_test_hex(baseline);console_put_char('/');process_test_hex(memory_free_pages());console_write_line("");
   for(u32 i=0;i<created;++i){
    if(kernel_stacks[i]&&pmm_page_is_allocated(kernel_stacks[i])){
     console_write("PROCTEST_DETAIL: kernel stack still allocated at ");process_test_hex(kernel_stacks[i]);console_write_line("");
    }
    if(directories[i]&&pmm_page_is_allocated(directories[i])){
     console_write("PROCTEST_DETAIL: page directory still allocated at ");process_test_hex(directories[i]);console_write_line("");
    }
    if(code_tables[i]&&pmm_page_is_allocated(code_tables[i])){
     console_write("PROCTEST_DETAIL: code page table still allocated at ");process_test_hex(code_tables[i]);console_write_line("");
    }
    if(stack_tables[i]&&pmm_page_is_allocated(stack_tables[i])){
     console_write("PROCTEST_DETAIL: stack page table still allocated at ");process_test_hex(stack_tables[i]);console_write_line("");
    }
   }
   return false;
  }
  if(resource_active_count()!=resource_baseline){
   console_write_line("PROCTEST: Resource Objects remain after process teardown.");
   return false;
  }
 }
 // Closing a Ring 3 GUI window must request exit without freeing the
 // currently executing process stack. Cleanup happens after it is scheduled out.
 const u32 close_pages=memory_free_pages(),close_resources=resource_active_count();
 const u32 deferred_pid=process_create("window-close-deferred",image,sizeof(image),PAGE_SIZE,0u);
 Process* deferred=find_pid(deferred_pid);
 if(!deferred){console_write_line("PROCTEST_DETAIL: deferred close process creation failed.");return false;}
 const ProcessHandle deferred_handle=deferred->handle;
 deferred->state=PROCESS_RUNNING;
 if(!process_request_terminate(deferred_handle)||!deferred->terminate_requested||
    deferred->state!=PROCESS_RUNNING||!process_handle_is_valid(deferred_handle)){
  console_write_line("PROCTEST_DETAIL: running-window close request was not deferred safely.");return false;
 }
 deferred->state=PROCESS_DEAD;
 if(!destroy_process(*deferred)||process_handle_is_valid(deferred_handle)||
    memory_free_pages()!=close_pages||resource_active_count()!=close_resources){
  console_write_line("PROCTEST_DETAIL: deferred window-close cleanup leaked resources.");return false;
 }
 const u32 blocked_pid=process_create("window-close-blocked",image,sizeof(image),PAGE_SIZE,0u);
 Process* blocked=find_pid(blocked_pid);
 if(!blocked){console_write_line("PROCTEST_DETAIL: blocked close process creation failed.");return false;}
 const ProcessHandle blocked_handle=blocked->handle;
 blocked->state=PROCESS_BLOCKED;blocked->sleep_ticks=100u;
 if(!process_request_terminate(blocked_handle)||process_handle_is_valid(blocked_handle)||
    memory_free_pages()!=close_pages||resource_active_count()!=close_resources){
  console_write_line("PROCTEST_DETAIL: blocked-window close did not release resources.");return false;
 }
 // Exercise the actual top-window close route used by the title-bar X
 // button and the shell's close command, with a live Ring 3 owner.
 if(console_gui_available()){
  const u32 x_close_pid=process_create("window-x-close-test",image,sizeof(image),PAGE_SIZE,0u);
  Process* x_close=find_pid(x_close_pid);
  if(!x_close){console_write_line("PROCTEST_DETAIL: X-close test process creation failed.");return false;}
  const ProcessHandle x_close_handle=x_close->handle;
  x_close->state=PROCESS_RUNNING;
  if(window_user_create(x_close_handle,"Window X-close test")!=x_close_handle){
   x_close->state=PROCESS_DEAD;(void)destroy_process(*x_close);
   console_write_line("PROCTEST_DETAIL: X-close test window creation failed.");return false;
  }
  const bool closed=window_close_top();
  if(!closed||!x_close->terminate_requested||x_close->state!=PROCESS_RUNNING||
     window_user_is_focused(x_close_handle)){
   (void)window_user_close(x_close_handle);
   x_close->state=PROCESS_DEAD;(void)destroy_process(*x_close);
   console_write_line("PROCTEST_DETAIL: title-bar/close route did not request owner termination.");return false;
  }
  x_close->state=PROCESS_DEAD;
  if(!destroy_process(*x_close)||process_handle_is_valid(x_close_handle)||
     memory_free_pages()!=baseline||resource_active_count()!=resource_baseline){
   console_write_line("PROCTEST_DETAIL: X-close owner teardown leaked resources.");return false;
  }
  console_write_line("Process GUI X-close lifecycle self-test: PASS");
 }
 console_write_line("Process GUI close lifecycle self-test: PASS");
 return memory_free_pages()==baseline&&resource_active_count()==resource_baseline;
}
void process_timer_tick(){
 for(u32 i=0;i<MAX_PROCESSES;++i){
  Process& p=processes[i];if(!p.used||p.state!=PROCESS_BLOCKED||!p.sleep_ticks)continue;
  --p.sleep_ticks;if(!p.sleep_ticks)p.state=PROCESS_READY;
 }
}
u32 process_current_id(){
 return current_index>=0&&current_index<(i32)MAX_PROCESSES&&
        process_identity_valid(processes[(u32)current_index],(u32)current_index)&&
        processes[(u32)current_index].state==PROCESS_RUNNING?processes[(u32)current_index].pid:0u;
}
ProcessHandle process_current_handle(){
 return current_index>=0&&current_index<(i32)MAX_PROCESSES&&
        process_identity_valid(processes[(u32)current_index],(u32)current_index)&&
        processes[(u32)current_index].state==PROCESS_RUNNING?processes[(u32)current_index].handle:0u;
}
bool process_handle_is_valid(ProcessHandle handle){return find_handle(handle)!=0;}
bool process_access_allowed(ProcessHandle actor,ProcessHandle target,u32 rights){
 if(!rights||(rights&~(PROCESS_ACCESS_QUERY|PROCESS_ACCESS_TERMINATE)))return false;
 Process* caller=find_handle(actor);Process* subject=find_handle(target);
 if(!caller||!subject)return false;
 if(actor==target)return rights==PROCESS_ACCESS_QUERY;
 const bool direct_child=subject->parent_handle==caller->handle&&subject->parent_pid==caller->pid;
 if(!direct_child)return false;
 if((rights&PROCESS_ACCESS_TERMINATE)&&subject->state==PROCESS_RUNNING)return false;
 return true;
}
bool process_terminate_handle(ProcessHandle actor,ProcessHandle target){
 if(!process_access_allowed(actor,target,PROCESS_ACCESS_TERMINATE))return false;
 Process* subject=find_handle(target);
 if(!subject||subject->state==PROCESS_RUNNING)return false;
 return destroy_process(*subject);
}
bool process_request_terminate(ProcessHandle target){
 Process* subject=find_handle(target);
 if(!subject)return false;
 subject->exit_code=0u;
 if(subject->state==PROCESS_RUNNING){
  subject->terminate_requested=true;
  return true;
 }
 subject->state=PROCESS_DEAD;
 return destroy_process(*subject);
}
