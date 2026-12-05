#include "paging.hpp"
#include "memory.hpp"
namespace {
const u32 PAGE_SIZE=4096u, PAGE_PRESENT=0x001u, PAGE_WRITABLE=0x002u, PAGE_USER=0x004u, PAGE_LARGE=0x080u;
const u32 USER_CODE_PDE=256u, USER_HEAP_PDE=384u, USER_STACK_PDE=511u;
u32 kernel_directory[1024] __attribute__((aligned(4096)));
bool enabled=false;
void zero_page(u32 address){u32* words=(u32*)address;for(u32 i=0;i<1024u;++i)words[i]=0;}
}
bool paging_init(){
 for(u32 i=0;i<1024u;++i)kernel_directory[i]=0;
 for(u32 i=0;i<256u;++i)kernel_directory[i]=(i*0x00400000u)|PAGE_PRESENT|PAGE_WRITABLE|PAGE_LARGE;
 u32 cr4;asm volatile("mov %%cr4,%0":"=r"(cr4));cr4|=(1u<<4);asm volatile("mov %0,%%cr4"::"r"(cr4):"memory");
 const u32 directory=(u32)kernel_directory;asm volatile("mov %0,%%cr3"::"r"(directory):"memory");
 u32 cr0;asm volatile("mov %%cr0,%0":"=r"(cr0));cr0|=(1u<<31)|(1u<<16);asm volatile("mov %0,%%cr0"::"r"(cr0):"memory");
 enabled=true;return true;
}
bool paging_is_enabled(){return enabled;}
u32 paging_kernel_directory(){return(u32)kernel_directory;}
void paging_switch(u32 directory){if(directory)asm volatile("mov %0,%%cr3"::"r"(directory):"memory");}
bool paging_create_address_space(AddressSpace* s){
 if(!s||!enabled)return false;
 s->directory=s->code_table=s->heap_table=s->stack_table=0;
 s->directory=pmm_alloc_pages(1);s->code_table=pmm_alloc_pages(1);s->heap_table=pmm_alloc_pages(1);s->stack_table=pmm_alloc_pages(1);
 if(!s->directory||!s->code_table||!s->heap_table||!s->stack_table){paging_destroy_address_space(s);return false;}
 zero_page(s->directory);zero_page(s->code_table);zero_page(s->heap_table);zero_page(s->stack_table);
 u32* pd=(u32*)s->directory;for(u32 i=0;i<256u;++i)pd[i]=kernel_directory[i];
 pd[USER_CODE_PDE]=s->code_table|7u;pd[USER_HEAP_PDE]=s->heap_table|7u;pd[USER_STACK_PDE]=s->stack_table|7u;
 return true;
}
void paging_destroy_address_space(AddressSpace* s){
 if(!s)return;
 if(s->directory)pmm_free_pages(s->directory,1);
 if(s->code_table)pmm_free_pages(s->code_table,1);
 if(s->heap_table)pmm_free_pages(s->heap_table,1);
 if(s->stack_table)pmm_free_pages(s->stack_table,1);
 s->directory=s->code_table=s->heap_table=s->stack_table=0;
}
bool paging_map_user(AddressSpace* s,u32 va,u32 pa){
 if(!s||!s->directory||(va&4095u)||(pa&4095u)||va<0x40000000u||va>=0x80000000u)return false;
 u32* pt=0;u32 pde=va>>22;
 if(pde==USER_CODE_PDE)pt=(u32*)s->code_table;else if(pde==USER_HEAP_PDE)pt=(u32*)s->heap_table;else if(pde==USER_STACK_PDE)pt=(u32*)s->stack_table;else return false;
 u32 index=(va>>12)&0x3FFu;if(pt[index]&PAGE_PRESENT)return false;pt[index]=pa|PAGE_PRESENT|PAGE_WRITABLE|PAGE_USER;return true;
}
bool paging_unmap_user(AddressSpace* s,u32 va,u32* pa){
 if(!s||(va&4095u))return false;
 u32* pt=0;u32 pde=va>>22;
 if(pde==USER_CODE_PDE)pt=(u32*)s->code_table;else if(pde==USER_HEAP_PDE)pt=(u32*)s->heap_table;else if(pde==USER_STACK_PDE)pt=(u32*)s->stack_table;else return false;
 u32 index=(va>>12)&0x3FFu;if(!(pt[index]&PAGE_PRESENT))return false;
 if(pa)*pa=pt[index]&0xFFFFF000u;pt[index]=0;return true;
}
bool paging_user_access(u32 directory,u32 va){
 if(!directory||va<0x40000000u||va>=0x80000000u)return false;
 u32* pd=(u32*)directory;u32 pde=pd[va>>22];
 if((pde&(PAGE_PRESENT|PAGE_USER))!=(PAGE_PRESENT|PAGE_USER)||(pde&PAGE_LARGE))return false;
 u32* pt=(u32*)(pde&0xFFFFF000u);u32 pte=pt[(va>>12)&0x3FFu];
 return(pte&(PAGE_PRESENT|PAGE_USER))==(PAGE_PRESENT|PAGE_USER);
}
