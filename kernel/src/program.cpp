#include "program.hpp"
#include "filesystem.hpp"
#include "memory.hpp"
#include "console.hpp"
#include "process.hpp"
namespace {
const u32 HEADER_SIZE=24u,MAX_PROGRAM_FILE=0x00400000u+HEADER_SIZE;
struct ProgramHeader{char magic[4];u32 version,file_size,memory_size,entry_offset,api_version;}__attribute__((packed));
u32 read_u32(const u8* d){return(u32)d[0]|((u32)d[1]<<8)|((u32)d[2]<<16)|((u32)d[3]<<24);}
}
u32 program_spawn(const char* path){
 if(!filesystem_ready()||!path||!*path){console_write_line("spawn: mount FAT32 and provide a filename.");return 0;}
 u32 file_size=0;
 if(!filesystem_file_size(path,&file_size)||file_size<HEADER_SIZE||file_size>MAX_PROGRAM_FILE){console_write_line("spawn: invalid file or unsupported program size.");return 0;}
 u8* file=(u8*)kmalloc(file_size+1u);if(!file){console_write_line("spawn: not enough kernel heap memory.");return 0;}
 u32 bytes=0;
 if(!filesystem_read_file(path,(char*)file,file_size+1u,&bytes)||bytes!=file_size){kfree(file);console_write_line("spawn: cannot read program file.");return 0;}
 ProgramHeader h;
 h.magic[0]=(char)file[0];h.magic[1]=(char)file[1];h.magic[2]=(char)file[2];h.magic[3]=(char)file[3];
 h.version=read_u32(file+4u);h.file_size=read_u32(file+8u);h.memory_size=read_u32(file+12u);
 h.entry_offset=read_u32(file+16u);h.api_version=read_u32(file+20u);
 if(h.magic[0]!='K'||h.magic[1]!='X'||h.magic[2]!='3'||h.magic[3]!='2'||
    h.version!=1u||h.api_version!=1u||h.file_size!=file_size-HEADER_SIZE||
    h.memory_size<h.file_size||!h.memory_size||h.memory_size>0x00400000u||h.entry_offset>=h.file_size){
  kfree(file);console_write_line("spawn: invalid KX32 header or ABI.");return 0;
 }
 const u32 pid=process_create(path,file+HEADER_SIZE,h.file_size,h.memory_size,h.entry_offset);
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
