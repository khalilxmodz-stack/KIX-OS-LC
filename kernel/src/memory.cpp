#include "memory.hpp"
namespace {
const u32 PAGE_SIZE=4096u,MAX_FRAMES=524288u,BITMAP_WORDS=MAX_FRAMES/32u;
const u32 FIRST_FRAME=256u,PROGRAM_BASE=0x01000000u,PROGRAM_CAPACITY=0x00400000u;
const u64 MAX_PHYSICAL_ADDRESS=0x80000000ull,KERNEL_DIRECT_MAP_LIMIT=0x40000000ull;
const u32 HEAP_MAGIC=0x4B495848u;
u32 used_bitmap[BITMAP_WORDS],usable_bitmap[BITMAP_WORDS],allocated_bitmap[BITMAP_WORDS];
u32 user_owner[MAX_FRAMES];
u32 user_owner_next[MAX_FRAMES],user_owner_prev[MAX_FRAMES];
u32 user_owner_head[256],user_owned_pages[256],user_owner_generation[256];
u32 free_frames=0,total_frames=0,heap_reserved=0,heap_used=0,next_search_frame=FIRST_FRAME;
bool program_area_supported=false,program_area_busy=false;
const u32 PMM_NO_FAILURE=0xFFFFFFFFu;
u32 fail_alloc_after=PMM_NO_FAILURE,fail_free_after=PMM_NO_FAILURE;
u32 pmm_irq_save(){u32 flags;asm volatile("pushfl; popl %0; cli":"=r"(flags)::"memory","cc");return flags;}
void pmm_irq_restore(u32 flags){asm volatile("pushl %0; popfl"::"r"(flags):"memory","cc");}
bool consume_pmm_failure(u32 operation){
 u32* counter=operation==PMM_FAULT_ALLOC?&fail_alloc_after:&fail_free_after;
 if(*counter==PMM_NO_FAILURE)return false;
 if(*counter){--*counter;return false;}
 *counter=PMM_NO_FAILURE;return true;
}
struct __attribute__((packed)) MultibootInfo{
 u32 flags,mem_lower,mem_upper,boot_device,command_line,modules_count,modules_address;
 u32 symbols[4],mmap_length,mmap_address,drives_length,drives_address,config_table,boot_loader_name,apm_table,vbe_control_info,vbe_mode_info;
 u16 vbe_mode,vbe_interface_segment,vbe_interface_offset,vbe_interface_length;
 u64 framebuffer_address;
 u32 framebuffer_pitch,framebuffer_width,framebuffer_height;
 u8 framebuffer_bpp,framebuffer_type;u16 framebuffer_color_reserved;
 u8 framebuffer_red_position,framebuffer_red_size;
 u8 framebuffer_green_position,framebuffer_green_size,framebuffer_blue_position,framebuffer_blue_size;
};
struct __attribute__((packed)) MemoryMapEntry{u32 size;u64 address,length;u32 type;};
extern "C" u8 __kernel_end;
struct HeapBlock{u32 size,requested,free,magic;HeapBlock* previous;HeapBlock* next;u32 reserved[2];};
HeapBlock* heap_head=0;
bool bit_is_set(const u32* map,u32 frame){return(map[frame/32u]&(1u<<(frame%32u)))!=0;}
void bit_set(u32* map,u32 frame){map[frame/32u]|=1u<<(frame%32u);}
void bit_clear(u32* map,u32 frame){map[frame/32u]&=~(1u<<(frame%32u));}
bool frame_is_free(u32 frame){return bit_is_set(usable_bitmap,frame)&&!bit_is_set(used_bitmap,frame);}
bool owner_id_valid(u32 owner){return (owner&0xFFu)!=0u&&(owner>>8)!=0u;}
u32 owner_slot(u32 owner){return owner&0xFFu;}
u32 owner_generation_value(u32 owner){return owner>>8;}
bool owner_registered(u32 owner){
 return owner_id_valid(owner)&&user_owner_generation[owner_slot(owner)]==owner_generation_value(owner);
}
void reserve_range(u64 start,u64 length){
 if(!length)return;u64 end=start+length;if(end<start||end>MAX_PHYSICAL_ADDRESS)end=MAX_PHYSICAL_ADDRESS;
 start&=~((u64)PAGE_SIZE-1u);end=(end+PAGE_SIZE-1u)&~((u64)PAGE_SIZE-1u);if(end>MAX_PHYSICAL_ADDRESS)end=MAX_PHYSICAL_ADDRESS;
 for(u64 a=start;a<end;a+=PAGE_SIZE){u32 f=(u32)(a/PAGE_SIZE);if(f>=FIRST_FRAME&&f<MAX_FRAMES&&bit_is_set(usable_bitmap,f)&&!bit_is_set(used_bitmap,f)){bit_set(used_bitmap,f);if(free_frames)--free_frames;}}
}
void add_usable_range(u64 start,u64 length){
 u64 end=start+length;if(end<start)end=MAX_PHYSICAL_ADDRESS;
 u64 ke=(u64)(u32)&__kernel_end;if(start<ke)start=ke;if(start<0x00100000ull)start=0x00100000ull;
 // The current kernel uses an identity direct map for the first GiB.
 if(end>KERNEL_DIRECT_MAP_LIMIT)end=KERNEL_DIRECT_MAP_LIMIT;
 start=(start+PAGE_SIZE-1u)&~((u64)PAGE_SIZE-1u);end&=~((u64)PAGE_SIZE-1u);
 for(u64 a=start;a+PAGE_SIZE<=end;a+=PAGE_SIZE){u32 f=(u32)(a/PAGE_SIZE);if(f>=FIRST_FRAME&&f<MAX_FRAMES&&!bit_is_set(usable_bitmap,f)){bit_set(usable_bitmap,f);bit_clear(used_bitmap,f);bit_clear(allocated_bitmap,f);++free_frames;++total_frames;}}
}
bool range_is_free(u32 address,u32 length){
 if((address&(PAGE_SIZE-1u))||!length||(u64)length>KERNEL_DIRECT_MAP_LIMIT||address>KERNEL_DIRECT_MAP_LIMIT-length)return false;
 u32 first=address/PAGE_SIZE,pages=(length+PAGE_SIZE-1u)/PAGE_SIZE;if(first<FIRST_FRAME||pages>MAX_FRAMES-first)return false;
 for(u32 i=0;i<pages;++i)if(!frame_is_free(first+i))return false;return true;
}
void pmm_initialize(u32 info_address){
 for(u32 i=0;i<BITMAP_WORDS;++i){used_bitmap[i]=0xFFFFFFFFu;usable_bitmap[i]=0;allocated_bitmap[i]=0;}
 for(u32 i=0;i<MAX_FRAMES;++i){user_owner[i]=0;user_owner_next[i]=0;user_owner_prev[i]=0;}
 for(u32 i=0;i<256u;++i){user_owner_head[i]=0;user_owned_pages[i]=0;user_owner_generation[i]=0;}
 free_frames=0;total_frames=0;next_search_frame=FIRST_FRAME;
 fail_alloc_after=fail_free_after=PMM_NO_FAILURE;
 if(info_address){
  const MultibootInfo* info=(const MultibootInfo*)info_address;
  if((info->flags&(1u<<6))&&info->mmap_address&&info->mmap_length>=24u){
   u32 offset=0;while(offset<=info->mmap_length-4u){
    u32 entry_size=*(const u32*)(info->mmap_address+offset);if(entry_size<20u||entry_size>info->mmap_length-offset-4u)break;
    const MemoryMapEntry* e=(const MemoryMapEntry*)(info->mmap_address+offset);if(e->type==1u)add_usable_range(e->address,e->length);offset+=entry_size+4u;
   }
   reserve_range(info_address,sizeof(MultibootInfo));reserve_range(info->mmap_address,info->mmap_length);
   if((info->flags&(1u<<3))&&info->modules_count&&info->modules_address){
    struct __attribute__((packed)) ModuleEntry{u32 start,end,string,reserved;};
    reserve_range(info->modules_address,(u64)info->modules_count*sizeof(ModuleEntry));const ModuleEntry* m=(const ModuleEntry*)info->modules_address;
    for(u32 i=0;i<info->modules_count;++i){if(m[i].end>=m[i].start)reserve_range(m[i].start,m[i].end-m[i].start);if(m[i].string){const char* s=(const char*)m[i].string;u32 n=0;while(n<4096u&&s[n])++n;reserve_range(m[i].string,n+1u);}}
   }
   if((info->flags&(1u<<2))&&info->command_line){const char* s=(const char*)info->command_line;u32 n=0;while(n<4096u&&s[n])++n;reserve_range(info->command_line,n+1u);}
  }else if(info->flags&1u){add_usable_range(0x00100000ull,(u64)info->mem_upper*1024ull);reserve_range(info_address,sizeof(MultibootInfo));}
 }

 program_area_supported=(u32)&__kernel_end<PROGRAM_BASE&&range_is_free(PROGRAM_BASE,PROGRAM_CAPACITY);
 if(program_area_supported)reserve_range(PROGRAM_BASE,PROGRAM_CAPACITY);
}
u32 align16(u32 value){if(value>0xFFFFFFF0u)return 0;return(value+15u)&~15u;}
HeapBlock* heap_expand(u32 minimum){
 if(minimum>0x7FFFFFFFu-(u32)sizeof(HeapBlock))return 0;
 u32 required=minimum+(u32)sizeof(HeapBlock),pages=(required+PAGE_SIZE-1u)/PAGE_SIZE;if(pages<4u)pages=4u;
 u32 address=pmm_alloc_pages(pages);if(!address)return 0;
 HeapBlock* b=(HeapBlock*)address;b->size=pages*PAGE_SIZE-(u32)sizeof(HeapBlock);b->requested=0;b->free=1;b->magic=HEAP_MAGIC;b->previous=0;b->next=0;
 if(!heap_head)heap_head=b;else{HeapBlock* t=heap_head;while(t->next)t=t->next;t->next=b;b->previous=t;}heap_reserved+=pages*PAGE_SIZE;return b;
}
void merge_next(HeapBlock* b){
 if(!b||b->magic!=HEAP_MAGIC||!b->next||b->next->magic!=HEAP_MAGIC||!b->next->free)return;
 if((u8*)b+sizeof(HeapBlock)+b->size!=(u8*)b->next)return;
 HeapBlock* n=b->next;b->size+=(u32)sizeof(HeapBlock)+n->size;b->next=n->next;if(b->next)b->next->previous=b;n->magic=0;
}
}
void memory_init(u32 info){heap_head=0;heap_reserved=0;heap_used=0;program_area_busy=false;pmm_initialize(info);}
bool memory_is_ready(){return free_frames>=16u&&total_frames>=256u;}
u32 memory_free_pages(){return free_frames;}u32 memory_total_pages(){return total_frames;}u32 memory_used_pages(){return total_frames-free_frames;}
u32 memory_heap_reserved_bytes(){return heap_reserved;}u32 memory_heap_used_bytes(){return heap_used;}
bool memory_heap_validate(){
 u32 reserved=0,used=0,blocks=0;HeapBlock* previous=0;
 for(HeapBlock* b=heap_head;b;b=b->next){
  const u32 address=(u32)b;
  if((address&15u)||address>=KERNEL_DIRECT_MAP_LIMIT||sizeof(HeapBlock)>KERNEL_DIRECT_MAP_LIMIT-address)return false;
  if(++blocks>heap_reserved/(u32)sizeof(HeapBlock)+1u)return false;
  if(b->magic!=HEAP_MAGIC||b->previous!=previous||b->free>1u||
     (b->size&15u)||b->requested>b->size)return false;
  if(b->size>0xFFFFFFFFu-(u32)sizeof(HeapBlock)||
     reserved>0xFFFFFFFFu-(u32)sizeof(HeapBlock)-b->size)return false;
  reserved+=(u32)sizeof(HeapBlock)+b->size;
  if(!b->free){if(used>0xFFFFFFFFu-b->requested)return false;used+=b->requested;}
  if(b->next){
   const u32 next=(u32)b->next;
   if((next&15u)||next>=KERNEL_DIRECT_MAP_LIMIT||sizeof(HeapBlock)>KERNEL_DIRECT_MAP_LIMIT-next)return false;
  }
  previous=b;
 }
 return reserved==heap_reserved&&used==heap_used;
}
bool memory_heap_self_test(){
 const u32 used_before=heap_used;
 void* a=kmalloc(31u);void* b=kmalloc(4097u);void* c=kmalloc(63u);
 if(!a||!b||!c){kfree(c);kfree(b);kfree(a);return false;}
 ((u8*)a)[0]=0xA5u;((u8*)b)[4096u]=0x5Au;((u8*)c)[0]=0x3Cu;
 if(((u8*)a)[0]!=0xA5u||((u8*)b)[4096u]!=0x5Au||
    ((u8*)c)[0]!=0x3Cu||!memory_heap_validate()){
  kfree(c);kfree(b);kfree(a);return false;
 }
 kfree(b);if(!memory_heap_validate()){kfree(c);kfree(a);return false;}
 kfree(a);kfree(c);
 return heap_used==used_before&&memory_heap_validate();
}
u32 memory_program_capacity(){return program_area_supported?PROGRAM_CAPACITY:0;}
void* memory_program_acquire(u32 size){if(!program_area_supported||program_area_busy||!size||size>PROGRAM_CAPACITY)return 0;program_area_busy=true;return(void*)PROGRAM_BASE;}
void memory_program_release(){program_area_busy=false;}
namespace {
u32 scan_free_run(u32 begin,u32 end,u32 count){
 u32 start=begin,run=0;
 for(u32 f=begin;f<end;++f){
  if(frame_is_free(f)){if(!run)start=f;++run;if(run==count)return start;}
  else run=0;
 }
 return 0;
}
}
u32 pmm_alloc_pages(u32 count){
 const u32 flags=pmm_irq_save();
 const u32 allocatable=(u32)(KERNEL_DIRECT_MAP_LIMIT/PAGE_SIZE);
 if(!count||count>allocatable-FIRST_FRAME||count>free_frames||consume_pmm_failure(PMM_FAULT_ALLOC)){pmm_irq_restore(flags);return 0;}
 u32 start=scan_free_run(next_search_frame,allocatable,count);
 if(!start&&next_search_frame>FIRST_FRAME)start=scan_free_run(FIRST_FRAME,next_search_frame,count);
 if(!start){pmm_irq_restore(flags);return 0;}
 for(u32 i=0;i<count;++i){bit_set(used_bitmap,start+i);bit_set(allocated_bitmap,start+i);user_owner[start+i]=0;user_owner_next[start+i]=0;user_owner_prev[start+i]=0;}
 free_frames-=count;next_search_frame=start+count;
 if(next_search_frame>=allocatable)next_search_frame=FIRST_FRAME;
 const u32 result=start*PAGE_SIZE;pmm_irq_restore(flags);return result;
}
bool pmm_register_user_owner(u32 owner){
 const u32 flags=pmm_irq_save();
 if(!owner_id_valid(owner)){pmm_irq_restore(flags);return false;}
 const u32 slot=owner_slot(owner),generation=owner_generation_value(owner);
 if(user_owner_generation[slot]==generation){pmm_irq_restore(flags);return true;}
 if(user_owner_head[slot]||user_owned_pages[slot]){pmm_irq_restore(flags);return false;}
 user_owner_generation[slot]=generation;pmm_irq_restore(flags);return true;
}
bool pmm_user_owner_is_registered(u32 owner){return owner_registered(owner);}
u32 pmm_alloc_user_pages(u32 owner,u32 count){
 const u32 flags=pmm_irq_save();
 if(!owner_registered(owner)||!count){pmm_irq_restore(flags);return 0;}
 const u32 slot=owner_slot(owner);
 const u32 address=pmm_alloc_pages(count);if(!address){pmm_irq_restore(flags);return 0;}
 const u32 first=address/PAGE_SIZE;
 for(u32 i=0;i<count;++i){
  const u32 frame=first+i;
  user_owner[frame]=owner;user_owner_prev[frame]=0;
  user_owner_next[frame]=user_owner_head[slot];
  if(user_owner_head[slot])user_owner_prev[user_owner_head[slot]]=frame;
  user_owner_head[slot]=frame;
 }
 user_owned_pages[slot]+=count;pmm_irq_restore(flags);return address;
}
u32 pmm_page_user_owner(u32 address){
 if((address&(PAGE_SIZE-1u))||address>=KERNEL_DIRECT_MAP_LIMIT)return 0;
 const u32 frame=address/PAGE_SIZE;
 if(frame<FIRST_FRAME||!bit_is_set(usable_bitmap,frame)||!bit_is_set(used_bitmap,frame)||!bit_is_set(allocated_bitmap,frame))return 0;
 return user_owner[frame];
}
bool pmm_page_is_user_owned(u32 address,u32 owner){
 return owner_registered(owner)&&pmm_page_user_owner(address)==owner;
}
u32 pmm_user_owner_page_count(u32 owner){
 return owner_registered(owner)?user_owned_pages[owner_slot(owner)]:0u;
}
bool pmm_user_owner_is_clean(u32 owner){
 return owner_registered(owner)&&user_owned_pages[owner_slot(owner)]==0u&&user_owner_head[owner_slot(owner)]==0u;
}
bool pmm_validate_user_pages(u32 address,u32 count,u32 owner){
 if(!owner_registered(owner)||(address&(PAGE_SIZE-1u))||!count)return false;
 const u32 slot=owner_slot(owner),first=address/PAGE_SIZE,limit=(u32)(KERNEL_DIRECT_MAP_LIMIT/PAGE_SIZE);
 if(first<FIRST_FRAME||first>=limit||count>limit-first||user_owned_pages[slot]<count)return false;
 for(u32 i=0;i<count;++i){
  const u32 frame=first+i;
  if(!bit_is_set(usable_bitmap,frame)||!bit_is_set(used_bitmap,frame)||
     !bit_is_set(allocated_bitmap,frame)||user_owner[frame]!=owner)return false;
  const u32 previous=user_owner_prev[frame],next=user_owner_next[frame];
  if(previous){
   if(previous<FIRST_FRAME||previous>=limit||user_owner[previous]!=owner||
      !bit_is_set(usable_bitmap,previous)||!bit_is_set(used_bitmap,previous)||
      !bit_is_set(allocated_bitmap,previous)||user_owner_next[previous]!=frame)return false;
  }else if(user_owner_head[slot]!=frame)return false;
  if(next){
   if(next<FIRST_FRAME||next>=limit||user_owner[next]!=owner||
      !bit_is_set(usable_bitmap,next)||!bit_is_set(used_bitmap,next)||
      !bit_is_set(allocated_bitmap,next)||user_owner_prev[next]!=frame)return false;
  }
 }
 return true;
}
bool pmm_free_user_pages(u32 address,u32 count,u32 owner){
 const u32 flags=pmm_irq_save();
 if(!pmm_validate_user_pages(address,count,owner)||consume_pmm_failure(PMM_FAULT_FREE)){
  pmm_irq_restore(flags);return false;
 }
 const u32 slot=owner_slot(owner),first=address/PAGE_SIZE;
 for(u32 i=0;i<count;++i){
  const u32 frame=first+i,previous=user_owner_prev[frame],next=user_owner_next[frame];
  if(previous)user_owner_next[previous]=next;else user_owner_head[slot]=next;
  if(next)user_owner_prev[next]=previous;
  user_owner[frame]=0;user_owner_next[frame]=0;user_owner_prev[frame]=0;
  bit_clear(allocated_bitmap,frame);bit_clear(used_bitmap,frame);++free_frames;
 }
 user_owned_pages[slot]-=count;
 pmm_irq_restore(flags);return true;
}
bool pmm_free_user_frames(const u32* addresses,u32 count,u32 owner){
 const u32 flags=pmm_irq_save();
 if(!addresses||!owner_registered(owner)||!count){pmm_irq_restore(flags);return false;}
 const u32 slot=owner_slot(owner),expected=user_owned_pages[slot];
 const u32 limit=(u32)(KERNEL_DIRECT_MAP_LIMIT/PAGE_SIZE);
 if(count>expected){pmm_irq_restore(flags);return false;}
 // Validate the entire owner chain before detaching any requested frame.
 u32 frame=user_owner_head[slot],previous=0,visited=0;
 if((expected==0u)!=(frame==0u)||expected>limit-FIRST_FRAME){pmm_irq_restore(flags);return false;}
 while(frame){
  if(frame<FIRST_FRAME||frame>=limit||visited>=expected||
     user_owner[frame]!=owner||user_owner_prev[frame]!=previous||
     !bit_is_set(usable_bitmap,frame)||!bit_is_set(used_bitmap,frame)||
     !bit_is_set(allocated_bitmap,frame)){pmm_irq_restore(flags);return false;}
  const u32 next=user_owner_next[frame];
  if(next&&(next<FIRST_FRAME||next>=limit||user_owner[next]!=owner||
            user_owner_prev[next]!=frame)){pmm_irq_restore(flags);return false;}
  previous=frame;frame=next;++visited;
 }
 if(visited!=expected){pmm_irq_restore(flags);return false;}
 // Validate requested frames and reject duplicates before changing links.
 for(u32 i=0;i<count;++i){
  const u32 address=addresses[i];
  if((address&(PAGE_SIZE-1u))||address>=KERNEL_DIRECT_MAP_LIMIT){pmm_irq_restore(flags);return false;}
  const u32 index=address/PAGE_SIZE;
  if(index<FIRST_FRAME||index>=limit||!bit_is_set(usable_bitmap,index)||
     !bit_is_set(used_bitmap,index)||!bit_is_set(allocated_bitmap,index)||
     user_owner[index]!=owner){pmm_irq_restore(flags);return false;}
  for(u32 j=0;j<i;++j)if(addresses[j]==address){pmm_irq_restore(flags);return false;}
 }
 if(consume_pmm_failure(PMM_FAULT_FREE)){pmm_irq_restore(flags);return false;}
 // Remove nodes by their current links; this remains correct for any input order.
 for(u32 i=0;i<count;++i){
  const u32 index=addresses[i]/PAGE_SIZE;
  const u32 prior=user_owner_prev[index],next=user_owner_next[index];
  if(prior)user_owner_next[prior]=next;else user_owner_head[slot]=next;
  if(next)user_owner_prev[next]=prior;
  user_owner[index]=0;user_owner_next[index]=0;user_owner_prev[index]=0;
  bit_clear(allocated_bitmap,index);bit_clear(used_bitmap,index);++free_frames;
 }
 user_owned_pages[slot]-=count;
 pmm_irq_restore(flags);return true;
}
u32 pmm_free_user_pages_by_owner(u32 owner){
 const u32 flags=pmm_irq_save();
 if(!owner_registered(owner)){pmm_irq_restore(flags);return 0;}
 const u32 slot=owner_slot(owner),expected=user_owned_pages[slot],limit=(u32)(KERNEL_DIRECT_MAP_LIMIT/PAGE_SIZE);
 u32 frame=user_owner_head[slot],previous=0,validated=0;
 // Validate the complete owner list before changing any allocator metadata.
 if((expected==0u)!=(frame==0u)||expected>limit-FIRST_FRAME){pmm_irq_restore(flags);return 0;}
 while(frame){
  if(frame<FIRST_FRAME||frame>=limit||validated>=expected||
     user_owner[frame]!=owner||user_owner_prev[frame]!=previous||
     !bit_is_set(usable_bitmap,frame)||!bit_is_set(used_bitmap,frame)||
     !bit_is_set(allocated_bitmap,frame)){pmm_irq_restore(flags);return 0;}
  const u32 next=user_owner_next[frame];
  if(next&&(next<FIRST_FRAME||next>=limit||user_owner[next]!=owner||
            user_owner_prev[next]!=frame)){pmm_irq_restore(flags);return 0;}
  previous=frame;frame=next;++validated;
 }
 if(validated!=expected){pmm_irq_restore(flags);return 0;}
 if(consume_pmm_failure(PMM_FAULT_FREE)){pmm_irq_restore(flags);return 0;}
 frame=user_owner_head[slot];
 while(frame){
  const u32 next=user_owner_next[frame];
  user_owner[frame]=0;user_owner_next[frame]=0;user_owner_prev[frame]=0;
  bit_clear(allocated_bitmap,frame);bit_clear(used_bitmap,frame);++free_frames;
  frame=next;
 }
 user_owner_head[slot]=0;user_owned_pages[slot]=0;
 pmm_irq_restore(flags);return validated;
}
bool pmm_page_is_allocated(u32 address){
 if((address&(PAGE_SIZE-1u))||address>=KERNEL_DIRECT_MAP_LIMIT)return false;
 const u32 frame=address/PAGE_SIZE;
 return frame>=FIRST_FRAME&&bit_is_set(usable_bitmap,frame)&&
        bit_is_set(used_bitmap,frame)&&bit_is_set(allocated_bitmap,frame);
}
bool pmm_range_is_allocated(u32 address,u32 count){
 if((address&(PAGE_SIZE-1u))||!count)return false;
 const u32 first=address/PAGE_SIZE;
 const u32 limit=(u32)(KERNEL_DIRECT_MAP_LIMIT/PAGE_SIZE);
 if(first<FIRST_FRAME||first>=limit||count>limit-first)return false;
 for(u32 i=0;i<count;++i)if(!pmm_page_is_allocated((first+i)*PAGE_SIZE))return false;
 return true;
}
bool pmm_free_pages(u32 address,u32 count){
 const u32 flags=pmm_irq_save();
 if((address&(PAGE_SIZE-1u))||!count){pmm_irq_restore(flags);return false;}
 const u32 first=address/PAGE_SIZE,limit=(u32)(KERNEL_DIRECT_MAP_LIMIT/PAGE_SIZE);
 if(first<FIRST_FRAME||first>=limit||count>limit-first){pmm_irq_restore(flags);return false;}
 for(u32 i=0;i<count;++i){
  const u32 frame=first+i;
  if(!bit_is_set(usable_bitmap,frame)||!bit_is_set(used_bitmap,frame)||
     !bit_is_set(allocated_bitmap,frame)||user_owner[frame]!=0u){pmm_irq_restore(flags);return false;}
 }
 if(consume_pmm_failure(PMM_FAULT_FREE)){pmm_irq_restore(flags);return false;}
 for(u32 i=0;i<count;++i){bit_clear(allocated_bitmap,first+i);bit_clear(used_bitmap,first+i);++free_frames;}
 pmm_irq_restore(flags);return true;
}
bool pmm_free_frames(const u32* addresses,u32 count){
 const u32 flags=pmm_irq_save();
 const u32 limit=(u32)(KERNEL_DIRECT_MAP_LIMIT/PAGE_SIZE);
 if(!addresses||!count||count>257u){pmm_irq_restore(flags);return false;}
 for(u32 i=0;i<count;++i){
  const u32 address=addresses[i];
  if((address&(PAGE_SIZE-1u))||address>=KERNEL_DIRECT_MAP_LIMIT){pmm_irq_restore(flags);return false;}
  const u32 frame=address/PAGE_SIZE;
  if(frame<FIRST_FRAME||frame>=limit||!bit_is_set(usable_bitmap,frame)||
     !bit_is_set(used_bitmap,frame)||!bit_is_set(allocated_bitmap,frame)||user_owner[frame]!=0u){pmm_irq_restore(flags);return false;}
  for(u32 j=0;j<i;++j)if(addresses[j]==address){pmm_irq_restore(flags);return false;}
 }
 if(consume_pmm_failure(PMM_FAULT_FREE)){pmm_irq_restore(flags);return false;}
 for(u32 i=0;i<count;++i){const u32 frame=addresses[i]/PAGE_SIZE;bit_clear(allocated_bitmap,frame);bit_clear(used_bitmap,frame);++free_frames;}
 pmm_irq_restore(flags);return true;
}
void* kmalloc(u32 size){
 if(!size)size=1u;u32 aligned=align16(size);if(!aligned)return 0;
 for(;;){HeapBlock* b=heap_head;while(b){
  if(b->magic==HEAP_MAGIC&&b->free&&b->size>=aligned){
   if(b->size>=aligned+(u32)sizeof(HeapBlock)+32u){
    HeapBlock* s=(HeapBlock*)((u8*)b+sizeof(HeapBlock)+aligned);s->size=b->size-aligned-(u32)sizeof(HeapBlock);
    s->requested=0;s->free=1;s->magic=HEAP_MAGIC;s->previous=b;s->next=b->next;if(s->next)s->next->previous=s;b->next=s;b->size=aligned;
   }
   b->free=0;b->requested=size;heap_used+=size;return(u8*)b+sizeof(HeapBlock);
  }b=b->next;
 }if(!heap_expand(aligned))return 0;}
}
void kfree(void* pointer){
 if(!pointer)return;HeapBlock* b=(HeapBlock*)((u8*)pointer-sizeof(HeapBlock));if(b->magic!=HEAP_MAGIC||b->free)return;
 if(heap_used>=b->requested)heap_used-=b->requested;b->requested=0;b->free=1;merge_next(b);if(b->previous&&b->previous->magic==HEAP_MAGIC&&b->previous->free)merge_next(b->previous);
}

void pmm_test_inject_failure(u32 operation,u32 successful_calls_before_failure){
 const u32 flags=pmm_irq_save();
 if(operation&PMM_FAULT_ALLOC)fail_alloc_after=successful_calls_before_failure;
 if(operation&PMM_FAULT_FREE)fail_free_after=successful_calls_before_failure;
 pmm_irq_restore(flags);
}
void pmm_test_clear_failures(){
 const u32 flags=pmm_irq_save();fail_alloc_after=fail_free_after=PMM_NO_FAILURE;pmm_irq_restore(flags);
}
bool memory_self_test(){
 pmm_test_clear_failures();
 const u32 baseline=memory_free_pages();
 u32 kernel=0;
 pmm_test_inject_failure(PMM_FAULT_ALLOC,0u);
 if(pmm_alloc_pages(1u)||memory_free_pages()!=baseline)goto failed;
 pmm_test_clear_failures();
 kernel=pmm_alloc_pages(2u);
 if(!kernel||memory_free_pages()!=baseline-2u)goto failed;
 pmm_test_inject_failure(PMM_FAULT_FREE,0u);
 if(pmm_free_pages(kernel,2u)||!pmm_range_is_allocated(kernel,2u)||memory_free_pages()!=baseline-2u)goto failed;
 pmm_test_clear_failures();
 if(!pmm_free_pages(kernel,2u)||memory_free_pages()!=baseline)goto failed;
 {
  const u32 a=pmm_alloc_pages(1u),b=pmm_alloc_pages(1u);const u32 pair[2]={a,b};
  if(!a||!b)goto failed;
  pmm_test_inject_failure(PMM_FAULT_FREE,0u);
  if(pmm_free_frames(pair,2u)||!pmm_page_is_allocated(a)||!pmm_page_is_allocated(b)||memory_free_pages()!=baseline-2u)goto failed;
  pmm_test_clear_failures();
  const u32 duplicate[2]={a,a};
  if(pmm_free_frames(duplicate,2u)||!pmm_page_is_allocated(a))goto failed;
  if(!pmm_free_frames(pair,2u)||memory_free_pages()!=baseline)goto failed;
 }
 {
  const u32 owner=0x000001FDu;
  if(!pmm_register_user_owner(owner))goto failed;
  const u32 address=pmm_alloc_user_pages(owner,2u);if(!address)goto failed;
  const u32 pair[2]={address,address+PAGE_SIZE};
  pmm_test_inject_failure(PMM_FAULT_FREE,0u);
  if(pmm_free_user_frames(pair,2u,owner)||pmm_user_owner_page_count(owner)!=2u||
     !pmm_validate_user_pages(address,2u,owner)||memory_free_pages()!=baseline-2u)goto failed;
  pmm_test_clear_failures();
  if(!pmm_free_user_frames(pair,2u,owner)||!pmm_user_owner_is_clean(owner)||memory_free_pages()!=baseline)goto failed;
  const u32 contiguous=pmm_alloc_user_pages(owner,1u);if(!contiguous)goto failed;
  pmm_test_inject_failure(PMM_FAULT_FREE,0u);
  if(pmm_free_user_pages(contiguous,1u,owner)||!pmm_validate_user_pages(contiguous,1u,owner)||
     memory_free_pages()!=baseline-1u)goto failed;
  pmm_test_clear_failures();
  if(!pmm_free_user_pages(contiguous,1u,owner)||!pmm_user_owner_is_clean(owner)||
     memory_free_pages()!=baseline)goto failed;
 }
 {
  const u32 owner=0x000001FCu;
  if(!pmm_register_user_owner(owner))goto failed;
  const u32 address=pmm_alloc_user_pages(owner,3u);if(!address)goto failed;
  pmm_test_inject_failure(PMM_FAULT_FREE,0u);
  if(pmm_free_user_pages_by_owner(owner)!=0u||pmm_user_owner_page_count(owner)!=3u||
     !pmm_validate_user_pages(address,3u,owner)||memory_free_pages()!=baseline-3u)goto failed;
  pmm_test_clear_failures();
  if(pmm_free_user_pages_by_owner(owner)!=3u||!pmm_user_owner_is_clean(owner)||
     memory_free_pages()!=baseline)goto failed;
 }
 pmm_test_clear_failures();
 return memory_free_pages()==baseline;
failed:
 pmm_test_clear_failures();
 return false;
}
