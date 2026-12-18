#include "program.hpp"
#include "filesystem.hpp"
#include "memory.hpp"
#include "console.hpp"
#include "process.hpp"
namespace {
const u32 HEADER_V1_SIZE=24u,HEADER_V2_SIZE=28u;
const u32 MAX_PROGRAM_FILE=0x00400000u+HEADER_V2_SIZE;
const u32 PAGE_SIZE=4096u,USER_IMAGE_BASE=0x40000000u,USER_IMAGE_LIMIT=0x00400000u;
const u32 ELF_HEADER_SIZE=52u,ELF_PROGRAM_HEADER_SIZE=32u,ELF_MAX_SEGMENTS=16u;
struct ProgramHeader{char magic[4];u32 version,file_size,memory_size,entry_offset,api_version,writable_offset;}__attribute__((packed));
struct ElfLoadSegment{u32 offset,address,file_size,memory_size,flags;};
u16 read_u16(const u8* d){return(u16)((u16)d[0]|((u16)d[1]<<8));}
u32 read_u32(const u8* d){return(u32)d[0]|((u32)d[1]<<8)|((u32)d[2]<<16)|((u32)d[3]<<24);}
bool add_u32(u32 a,u32 b,u32* out){if(!out||a>0xFFFFFFFFu-b)return false;*out=a+b;return true;}
u32 page_down(u32 value){return value&~(PAGE_SIZE-1u);}
bool page_up(u32 value,u32* out){if(value>0xFFFFFFFFu-(PAGE_SIZE-1u))return false;*out=(value+PAGE_SIZE-1u)&~(PAGE_SIZE-1u);return true;}
bool build_native_elf_image(const u8* file,u32 file_size,u8** output,u32* image_size,u32* entry_offset,u32* writable_offset){
 if(!file||!output||!image_size||!entry_offset||!writable_offset||file_size<ELF_HEADER_SIZE)return false;
 if(file[0]!=0x7Fu||file[1]!='E'||file[2]!='L'||file[3]!='F'||file[4]!=1u||file[5]!=1u||file[6]!=1u)return false;
 if(read_u16(file+16u)!=2u||read_u16(file+18u)!=3u||read_u32(file+20u)!=1u)return false;
 const u32 entry=read_u32(file+24u),phoff=read_u32(file+28u);
 const u32 ehsize=read_u16(file+40u),phentsize=read_u16(file+42u),phnum=read_u16(file+44u);
 if(ehsize<ELF_HEADER_SIZE||phentsize!=ELF_PROGRAM_HEADER_SIZE||!phnum||phnum>ELF_MAX_SEGMENTS||
    phoff>file_size||phnum>(file_size-phoff)/ELF_PROGRAM_HEADER_SIZE)return false;
 ElfLoadSegment segments[ELF_MAX_SEGMENTS];u32 count=0,min_address=0xFFFFFFFFu,max_address=0,previous_end=0;
 bool have_previous=false,entry_executable=false,writable_seen=false;u32 first_writable=0xFFFFFFFFu,last_readonly_end=0;
 for(u32 i=0;i<phnum;++i){
  const u8* ph=file+phoff+i*ELF_PROGRAM_HEADER_SIZE;const u32 type=read_u32(ph);
  if(type==2u||type==3u)return false;
  if(type!=1u)continue;
  const u32 offset=read_u32(ph+4u),address=read_u32(ph+8u),filesz=read_u32(ph+16u);
  const u32 memsz=read_u32(ph+20u),flags=read_u32(ph+24u),alignment=read_u32(ph+28u);
  if(!memsz)continue;
  u32 segment_end=0;
  if(filesz>memsz||offset>file_size||filesz>file_size-offset||!add_u32(address,memsz,&segment_end))return false;
  if(alignment>1u&&((alignment&(alignment-1u))||((address&(alignment-1u))!=(offset&(alignment-1u)))))return false;
  if(have_previous&&address<previous_end)return false;
  previous_end=segment_end;have_previous=true;
  if(count>=ELF_MAX_SEGMENTS)return false;
  segments[count++]={offset,address,filesz,memsz,flags};
  if(address<min_address)min_address=address;if(segment_end>max_address)max_address=segment_end;
  if((flags&1u)&&entry>=address&&entry<segment_end)entry_executable=true;
  if(flags&2u){
   if(flags&1u)return false;
   if(!writable_seen){if((address&(PAGE_SIZE-1u))||address<last_readonly_end)return false;first_writable=address;writable_seen=true;}
  }else{
   if(writable_seen)return false;
   if(segment_end>last_readonly_end)last_readonly_end=segment_end;
  }
 }
 if(!count||!entry_executable||min_address==0xFFFFFFFFu)return false;
 const u32 base=page_down(min_address);u32 limit=0;
 if(base!=USER_IMAGE_BASE||!page_up(max_address,&limit)||limit<base||limit-base>USER_IMAGE_LIMIT||entry<base||entry>=limit)return false;
 const u32 span=limit-base;
 if(writable_seen&&(first_writable<base||first_writable-base>=span))return false;
 u8* image=(u8*)kmalloc(span);if(!image)return false;
 for(u32 i=0;i<span;++i)image[i]=0;
 for(u32 i=0;i<count;++i){
  const ElfLoadSegment& segment=segments[i];const u32 destination=segment.address-base;
  for(u32 j=0;j<segment.file_size;++j)image[destination+j]=file[segment.offset+j];
 }
 *output=image;*image_size=span;*entry_offset=entry-base;
 *writable_offset=writable_seen?first_writable-base:0xFFFFFFFFu;return true;
}
u32 spawn_native_elf(const char* path,const u8* file,u32 file_size){
 u8* image=0;u32 image_size=0,entry_offset=0,writable_offset=0xFFFFFFFFu;
 if(!build_native_elf_image(file,file_size,&image,&image_size,&entry_offset,&writable_offset)){
  console_write_line("spawn: invalid ELF32 i386 executable (static ET_EXEC required).");return 0;
 }
 const u32 pid=process_create(path,image,image_size,image_size,entry_offset,writable_offset);
 kfree(image);if(!pid)console_write_line("spawn: ELF process creation failed.");return pid;
}
}
u32 program_spawn(const char* path){
 if(!filesystem_ready()||!path||!*path){console_write_line("spawn: mount FAT32 and provide a filename.");return 0;}
 u32 file_size=0;
 if(!filesystem_file_size(path,&file_size)||file_size<HEADER_V1_SIZE||file_size>MAX_PROGRAM_FILE){
  console_write_line("spawn: invalid file or unsupported program size.");return 0;
 }
 u8* file=(u8*)kmalloc(file_size+1u);if(!file){console_write_line("spawn: not enough kernel heap memory.");return 0;}
 u32 bytes=0;
 if(!filesystem_read_file(path,(char*)file,file_size+1u,&bytes)||bytes!=file_size){
  kfree(file);console_write_line("spawn: cannot read program file.");return 0;
 }
 if(file_size>=4u&&file[0]==0x7Fu&&file[1]=='E'&&file[2]=='L'&&file[3]=='F'){
  const u32 pid=spawn_native_elf(path,file,file_size);kfree(file);return pid;
 }
 ProgramHeader h={};
 h.magic[0]=(char)file[0];h.magic[1]=(char)file[1];h.magic[2]=(char)file[2];h.magic[3]=(char)file[3];
 h.version=read_u32(file+4u);h.file_size=read_u32(file+8u);h.memory_size=read_u32(file+12u);
 h.entry_offset=read_u32(file+16u);h.api_version=read_u32(file+20u);
 const u32 header_size=h.version==2u?HEADER_V2_SIZE:HEADER_V1_SIZE;
 h.writable_offset=h.version==2u?read_u32(file+24u):0xFFFFFFFFu;
 if(h.magic[0]!='K'||h.magic[1]!='X'||h.magic[2]!='3'||h.magic[3]!='2'||
    (h.version!=1u&&h.version!=2u)||h.api_version!=1u||h.file_size!=file_size-header_size||
    h.memory_size<h.file_size||!h.memory_size||h.memory_size>USER_IMAGE_LIMIT||h.entry_offset>=h.file_size||
    (h.version==2u&&(h.writable_offset>h.memory_size||(h.writable_offset&4095u)))){
  kfree(file);console_write_line("spawn: invalid KX32 header or ABI.");return 0;
 }
 const u32 pid=process_create(path,file+header_size,h.file_size,h.memory_size,h.entry_offset,h.writable_offset);
 kfree(file);if(!pid)console_write_line("spawn: process creation failed.");return pid;
}
bool program_run(const char* path){
 const u32 pid=program_spawn(path);if(!pid)return false;
 console_write("Running process ");char digits[11];u32 count=0,value=pid;
 do{digits[count++]=(char)('0'+value%10u);value/=10u;}while(value&&count<10u);
 while(count)console_put_char(digits[--count]);console_write_line(" in Ring 3.");
 process_execute_all();return true;
}
void program_run_all(){process_execute_all();}
void program_list(){process_list();}
bool program_kill(u32 pid){const bool result=process_kill(pid);if(result)process_reap();return result;}
