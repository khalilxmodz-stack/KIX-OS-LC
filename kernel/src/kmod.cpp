#include "kmod.hpp"
#include "filesystem.hpp"
#include "memory.hpp"
#include "console.hpp"
#include "service.hpp"
#include "resource.hpp"

namespace {
const u32 MAX_MODULES=8u,MAX_SECTIONS=64u,MAX_FILE_SIZE=512u*1024u,MAX_IMAGE_SIZE=1024u*1024u;
const u32 ELF_MAGIC=0x464C457Fu,ET_REL=1u,EM_386=3u,EV_CURRENT=1u;
const u32 SHT_SYMTAB=2u,SHT_STRTAB=3u,SHT_RELA=4u,SHT_NOBITS=8u,SHT_REL=9u;
const u32 SHF_ALLOC=2u,SHN_UNDEF=0u,SHN_ABS=0xFFF1u;
const u32 R_386_NONE=0u,R_386_32=1u,R_386_PC32=2u,R_386_PLT32=4u;
struct __attribute__((packed)) ElfHeader {
 u8 ident[16];u16 type,machine;u32 version,entry,program_offset,section_offset,flags;
 u16 header_size,program_entry_size,program_count,section_entry_size,section_count,string_section;
};
struct __attribute__((packed)) ElfSection {
 u32 name,type,flags,address,offset,size,link,info,alignment,entry_size;
};
struct __attribute__((packed)) ElfSymbol {u32 name,value,size;u8 info,other;u16 section;};
struct __attribute__((packed)) ElfRelocation {u32 offset,info;};
struct SectionMap {u32 address,size;bool loaded;};
typedef bool (*ModuleInit)();
typedef void (*ModuleExit)();
const u32 MODULE_RESOURCE_OWNER=0xFFFFFFFCu;
struct Module {bool active;bool exit_called;bool counted;char name[32];u32 base,pages;ModuleExit exit;ResourceHandle object;};
Module modules[MAX_MODULES];
u32 loaded_count=0;

bool range_ok(u32 total,u32 offset,u32 length){return offset<=total&&length<=total-offset;}
u32 read32(const u8* p){return(u32)p[0]|((u32)p[1]<<8)|((u32)p[2]<<16)|((u32)p[3]<<24);}
void write32(u8* p,u32 value){p[0]=(u8)value;p[1]=(u8)(value>>8);p[2]=(u8)(value>>16);p[3]=(u8)(value>>24);}
bool get_string(const u8* table,u32 size,u32 offset,const char** value){
 if(!table||!value||offset>=size)return false;
 u32 end=offset;while(end<size&&table[end])++end;
 if(end==size)return false;*value=(const char*)table+offset;return true;
}
bool same_text(const char* a,const char* b){
 if(!a||!b)return false;while(*a&&*b){if(*a++!=*b++)return false;}return *a==0&&*b==0;
}
void copy_name(char* out,const char* in){
 u32 i=0;if(in)while(in[i]&&i<31u){out[i]=in[i];++i;}out[i]=0;
}
u32 align_value(u32 value,u32 alignment){
 if(alignment<=1u)return value;
 if((alignment&(alignment-1u))!=0u||alignment>4096u)return 0xFFFFFFFFu;
 const u32 mask=alignment-1u;if(value>0xFFFFFFFFu-mask)return 0xFFFFFFFFu;
 return(value+mask)&~mask;
}
u32 resolve_symbol(const char* name){
 if(same_text(name,"kix_console_write"))return(u32)&kix_console_write;
 if(same_text(name,"kix_console_write_line"))return(u32)&kix_console_write_line;
 if(same_text(name,"kix_alloc"))return(u32)&kix_alloc;
 if(same_text(name,"kix_free"))return(u32)&kix_free;
 if(same_text(name,"kix_uptime_ticks"))return(u32)&kix_uptime_ticks;
 return 0u;
}
bool symbol_value(const u8* file,u32 file_size,const ElfSection* sections,u32 section_count,
                  const ElfSection& symtab,u32 symbol_index,const SectionMap* maps,u32* result){
 if(symtab.entry_size!=sizeof(ElfSymbol)||symtab.size%sizeof(ElfSymbol)!=0u||
    !range_ok(file_size,symtab.offset,symtab.size)||symtab.link>=section_count)return false;
 const u32 symbol_count=symtab.size/(u32)sizeof(ElfSymbol);
 if(symbol_index>=symbol_count)return false;
 const ElfSection& strings=sections[symtab.link];
 if(strings.type!=SHT_STRTAB||!range_ok(file_size,strings.offset,strings.size))return false;
 const ElfSymbol* symbols=(const ElfSymbol*)(file+symtab.offset);
 const ElfSymbol& symbol=symbols[symbol_index];
 if(symbol.section==SHN_UNDEF){
  const char* name=0;if(!get_string(file+strings.offset,strings.size,symbol.name,&name))return false;
  *result=resolve_symbol(name);
  if(!*result&&(symbol.info>>4)==2u){*result=0u;return true;}
  return *result!=0u;
 }
 if(symbol.section==SHN_ABS){*result=symbol.value;return true;}
 if(symbol.section>=section_count||!maps[symbol.section].loaded)return false;
 if(symbol.value>maps[symbol.section].size)return false;
 *result=maps[symbol.section].address+symbol.value;return true;
}
bool relocate_sections(const u8* file,u32 file_size,const ElfSection* sections,u32 section_count,
                       const SectionMap* maps,u32 symtab_index){
 const ElfSection& symtab=sections[symtab_index];
 if(symtab.type!=SHT_SYMTAB)return false;
 for(u32 i=0;i<section_count;++i){
  const ElfSection& rel_section=sections[i];
  if(rel_section.type==SHT_RELA)return false;
  if(rel_section.type!=SHT_REL)continue;
  if(rel_section.link!=symtab_index||rel_section.info>=section_count||
     !maps[rel_section.info].loaded||rel_section.entry_size!=sizeof(ElfRelocation)||
     rel_section.size%sizeof(ElfRelocation)!=0u||
     !range_ok(file_size,rel_section.offset,rel_section.size))return false;
  const ElfSection& target=sections[rel_section.info];
  const u32 count=rel_section.size/(u32)sizeof(ElfRelocation);
  const ElfRelocation* rel=(const ElfRelocation*)(file+rel_section.offset);
  for(u32 r=0;r<count;++r){
   const u32 type=rel[r].info&0xFFu,symbol_index=rel[r].info>>8;
   if(type==R_386_NONE)continue;
   if(type!=R_386_32&&type!=R_386_PC32&&type!=R_386_PLT32)return false;
   if(rel[r].offset>target.size||target.size-rel[r].offset<4u)return false;
   u32 symbol=0;if(!symbol_value(file,file_size,sections,section_count,symtab,symbol_index,maps,&symbol))return false;
   u8* patch=(u8*)(maps[rel_section.info].address+rel[r].offset);
   const u32 addend=read32(patch);
   const u32 place=(u32)patch;
   write32(patch,type==R_386_32?symbol+addend:symbol+addend-place);
  }
 }
 return true;
}
bool release_module_resource(u32 owner,void* raw,u32 size){
 if(owner!=MODULE_RESOURCE_OWNER||!raw||size!=sizeof(Module))return false;
 Module* module=(Module*)raw;
 if(!module->active)return true;
 if(!module->exit_called){
  module->exit_called=true;
  if(module->exit)module->exit();
 }
 if(!pmm_free_pages(module->base,module->pages))return false;
 module->active=false;module->base=module->pages=0;module->exit=0;module->object=0;
 if(module->counted&&loaded_count)--loaded_count;
 module->counted=false;
 return true;
}
bool load_elf(const u8* file,u32 file_size,const char* name,Module* output){
 if(!file||!output||file_size<sizeof(ElfHeader))return false;
 const ElfHeader* h=(const ElfHeader*)file;
 if(read32(file)!=ELF_MAGIC||h->ident[4]!=1u||h->ident[5]!=1u||h->ident[6]!=EV_CURRENT||
    h->type!=ET_REL||h->machine!=EM_386||h->version!=EV_CURRENT||
    h->header_size!=sizeof(ElfHeader)||h->section_entry_size!=sizeof(ElfSection)||
    !h->section_count||h->section_count>MAX_SECTIONS||h->string_section>=h->section_count||
    !range_ok(file_size,h->section_offset,(u32)h->section_count*(u32)sizeof(ElfSection)))return false;
 const ElfSection* sections=(const ElfSection*)(file+h->section_offset);
 if(sections[h->string_section].type!=SHT_STRTAB||
    !range_ok(file_size,sections[h->string_section].offset,sections[h->string_section].size))return false;
 u32 symtab_index=0,symtabs=0,total=0;
 SectionMap maps[MAX_SECTIONS]={};
 for(u32 i=0;i<h->section_count;++i){
  const ElfSection& s=sections[i];
  if(s.type==SHT_SYMTAB){symtab_index=i;++symtabs;}
  if(!(s.flags&SHF_ALLOC)||s.size==0u)continue;
  if(s.type!=1u&&s.type!=SHT_NOBITS)return false;
  if(s.type!=SHT_NOBITS&&!range_ok(file_size,s.offset,s.size))return false;
  const u32 alignment=align_value(0u,s.alignment?s.alignment:1u);
  if(alignment==0xFFFFFFFFu)return false;
  total=align_value(total,s.alignment?s.alignment:1u);
  if(total==0xFFFFFFFFu||s.size>MAX_IMAGE_SIZE-total)return false;
  maps[i].address=total;maps[i].size=s.size;maps[i].loaded=true;total+=s.size;
 }
 if(symtabs!=1u||!total||total>MAX_IMAGE_SIZE)return false;
 const ElfSection& module_symbols=sections[symtab_index];
 if(module_symbols.link>=h->section_count||module_symbols.type!=SHT_SYMTAB||
    module_symbols.entry_size!=sizeof(ElfSymbol)||module_symbols.size%sizeof(ElfSymbol)!=0u||
    !range_ok(file_size,module_symbols.offset,module_symbols.size)||
    sections[module_symbols.link].type!=SHT_STRTAB||
    !range_ok(file_size,sections[module_symbols.link].offset,sections[module_symbols.link].size))return false;
 const u32 pages=(total+4095u)/4096u;
 const u32 base=pmm_alloc_pages(pages);if(!base)return false;
 // The caller reserved a Resource Object before entering the loader. Publish
 // the allocation immediately so every later failure path is reclaimable.
 output->active=true;output->exit_called=false;output->counted=false;
 output->base=base;output->pages=pages;output->exit=0;
 copy_name(output->name,name);
 for(u32 i=0;i<pages*4096u;++i)((u8*)base)[i]=0;
 for(u32 i=0;i<h->section_count;++i)if(maps[i].loaded){
  const u32 offset=maps[i].address;maps[i].address=base+offset;
  if(sections[i].type!=SHT_NOBITS){
   for(u32 b=0;b<sections[i].size;++b)((u8*)maps[i].address)[b]=file[sections[i].offset+b];
  }
 }
 if(!relocate_sections(file,file_size,sections,h->section_count,maps,symtab_index))
  return false;
 const ElfSection& symtab=sections[symtab_index];
 const ElfSection& strings=sections[symtab.link];
 const ElfSymbol* syms=(const ElfSymbol*)(file+symtab.offset);
 const u32 count=symtab.size/(u32)sizeof(ElfSymbol);
 ModuleInit init=0;ModuleExit exit=0;
 for(u32 i=0;i<count;++i){
  const char* symbol_name=0;if(!get_string(file+strings.offset,strings.size,syms[i].name,&symbol_name))continue;
  u32 address=0;
  if(same_text(symbol_name,"kix_module_init")&&symbol_value(file,file_size,sections,h->section_count,symtab,i,maps,&address))init=(ModuleInit)address;
  else if(same_text(symbol_name,"kix_module_exit")&&symbol_value(file,file_size,sections,h->section_count,symtab,i,maps,&address))exit=(ModuleExit)address;
 }
 output->exit=exit;
 if(!init||!init()){
  if(exit){output->exit_called=true;exit();}
  return false;
 }
 return true;
}
}

extern "C" void kix_console_write(const char* text){console_write(text);}
extern "C" void kix_console_write_line(const char* text){console_write_line(text);}
extern "C" void* kix_alloc(u32 size){return kmalloc(size);}
extern "C" void kix_free(void* pointer){kfree(pointer);}
extern "C" u32 kix_uptime_ticks(){return service_uptime_ticks();}

bool kmod_load(const char* path){
 if(!filesystem_ready()||!path||!*path){console_write_line("kmod: mount FAT32 and provide a module file.");return false;}
 if(loaded_count>=MAX_MODULES){console_write_line("kmod: module table is full.");return false;}
 u32 size=0;if(!filesystem_file_size(path,&size)||size<sizeof(ElfHeader)||size>MAX_FILE_SIZE){console_write_line("kmod: invalid or oversized ELF32 module.");return false;}
 u8* file=(u8*)kmalloc(size+1u);if(!file){console_write_line("kmod: not enough kernel memory.");return false;}
 u32 read=0;const bool read_ok=filesystem_read_file(path,(char*)file,size+1u,&read)&&read==size;
 if(!read_ok){kfree(file);console_write_line("kmod: file read failed.");return false;}
 const char* name=path;for(u32 i=0;path[i];++i)if(path[i]=='/'||path[i]=='\\')name=path+i+1u;
 u32 slot=MAX_MODULES;
 for(u32 i=0;i<MAX_MODULES;++i){
  if(modules[i].active&&same_text(modules[i].name,name)){
   kfree(file);console_write_line("kmod: module is already loaded.");return false;
  }
  if(!modules[i].active&&slot==MAX_MODULES)slot=i;
 }
 if(slot==MAX_MODULES){kfree(file);console_write_line("kmod: module table is full.");return false;}
 Module& module=modules[slot];module={};copy_name(module.name,name);
 // Reserve the lifetime object before running module initialization. Even a
 // failed initializer therefore has a tracked slot that can be discarded.
 module.object=resource_create(MODULE_RESOURCE_OWNER,RESOURCE_TYPE_KERNEL_MODULE,
                               &module,sizeof(module),release_module_resource);
 if(!module.object){kfree(file);console_write_line("kmod: resource table is full.");return false;}
 const ResourceHandle object=module.object;
 const bool ok=load_elf(file,size,name,&module);kfree(file);
 if(!ok){
  if(resource_release(object,MODULE_RESOURCE_OWNER))module={};
  else console_write_line("kmod: failed-load cleanup deferred; module resource remains owned.");
  console_write_line("kmod: rejected ELF32 module or initialization failed.");return false;
 }
 module.object=object;module.counted=true;++loaded_count;
 console_write("kmod: loaded Ring 0 module ");console_write_line(module.name);return true;
}
bool kmod_unload(const char* name){
 if(!name||!*name)return false;
 for(u32 i=0;i<MAX_MODULES;++i)if(modules[i].active&&same_text(modules[i].name,name)){
  char saved_name[32];copy_name(saved_name,modules[i].name);
  const ResourceHandle object=modules[i].object;
  if(!object||!resource_release(object,MODULE_RESOURCE_OWNER)){
   console_write_line("kmod: unload deferred; module resources remain owned.");
   return false;
  }
  console_write("kmod: unloaded ");console_write_line(saved_name);return true;
 }
 console_write_line("kmod: module not found.");return false;
}
void kmod_list(){
 console_write_line("KERNEL MODULES (RING 0)");
 for(u32 i=0;i<MAX_MODULES;++i)if(modules[i].active){
  console_write(modules[i].name);
  console_write(!modules[i].counted?"  LOAD-ROLLBACK-PENDING  base=0x":
                (modules[i].exit_called?"  EXITED-PENDING-RECLAIM  base=0x":"  RING 0  base=0x"));const char h[]="0123456789ABCDEF";u32 v=modules[i].base;for(i32 shift=28;shift>=0;shift-=4)console_put_char(h[(v>>(u32)shift)&15u]);console_write_line("");}
 console_write("Loaded modules: ");char digits[10];u32 n=0,v=loaded_count;if(!v)console_put_char('0');else{while(v&&n<10u){digits[n++]=(char)('0'+v%10u);v/=10u;}while(n)console_put_char(digits[--n]);}console_write_line("");
}
u32 kmod_count(){return loaded_count;}
