#include "paging.hpp"
#include "memory.hpp"
namespace {
const u32 PAGE_SIZE=4096u, PAGE_PRESENT=0x001u, PAGE_WRITABLE=0x002u, PAGE_USER=0x004u, PAGE_LARGE=0x080u;
const u32 USER_FIRST_PDE=256u, USER_LAST_PDE=511u, MMIO_PDE=768u, MMIO_BASE=0xC0000000u;
u32 kernel_directory[1024] __attribute__((aligned(4096)));
u32 active_directory=0,mmio_page_table=0,mmio_pages_used=0;
bool enabled=false;
void zero_page(u32 address){u32* words=(u32*)address;for(u32 i=0;i<1024u;++i)words[i]=0;}
void invalidate(u32 address){asm volatile("invlpg (%0)"::"r"(address):"memory");}
bool valid_user_va(u32 va){return va>=0x40000000u&&va<0x80000000u;}
bool locate_page_table(const AddressSpace* s,u32 va,u32** table){
    if(!s||!s->directory||!valid_user_va(va))return false;
    const u32 pde=va>>22;
    if(pde<USER_FIRST_PDE||pde>USER_LAST_PDE)return false;
    const u32 slot=pde-USER_FIRST_PDE;
    if(!s->tables[slot])return false;
    *table=(u32*)s->tables[slot];
    return true;
}
}
bool paging_init(){
    for(u32 i=0;i<1024u;++i)kernel_directory[i]=0;
    for(u32 i=0;i<256u;++i)kernel_directory[i]=(i*0x00400000u)|PAGE_PRESENT|PAGE_WRITABLE|PAGE_LARGE;
    mmio_page_table=pmm_alloc_pages(1u);mmio_pages_used=0;
    if(!mmio_page_table)return false;
    zero_page(mmio_page_table);
    kernel_directory[MMIO_PDE]=mmio_page_table|PAGE_PRESENT|PAGE_WRITABLE;
    u32 cr4;asm volatile("mov %%cr4,%0":"=r"(cr4));cr4|=(1u<<4);asm volatile("mov %0,%%cr4"::"r"(cr4):"memory");
    active_directory=(u32)kernel_directory;
    asm volatile("mov %0,%%cr3"::"r"(active_directory):"memory");
    u32 cr0;asm volatile("mov %%cr0,%0":"=r"(cr0));cr0|=(1u<<31)|(1u<<16);asm volatile("mov %0,%%cr0"::"r"(cr0):"memory");
    enabled=true;return true;
}
bool paging_is_enabled(){return enabled;}
bool paging_map_mmio(u32 physical,u32 length,u32* virtual_address){
    if(!enabled||!mmio_page_table||!length||length>0x00400000u)return false;
    if(physical>0xFFFFFFFFu-(length-1u))return false;
    const u32 offset=physical&(PAGE_SIZE-1u);
    const u32 span=offset+length;
    const u32 pages=(span+PAGE_SIZE-1u)/PAGE_SIZE;
    if(!pages||pages>1024u-mmio_pages_used)return false;
    const u32 physical_base=physical&0xFFFFF000u;
    const u32 virtual_base=MMIO_BASE+mmio_pages_used*PAGE_SIZE;
    u32* table=(u32*)mmio_page_table;
    for(u32 i=0;i<pages;++i)if(table[mmio_pages_used+i]&PAGE_PRESENT)return false;
    for(u32 i=0;i<pages;++i){
        table[mmio_pages_used+i]=(physical_base+i*PAGE_SIZE)|PAGE_PRESENT|PAGE_WRITABLE|0x010u|0x008u;
        invalidate(virtual_base+i*PAGE_SIZE);
    }
    mmio_pages_used+=pages;
    if(virtual_address)*virtual_address=virtual_base+offset;
    return true;
}

u32 paging_kernel_directory(){return(u32)kernel_directory;}
void paging_switch(u32 directory){
    if(!directory||directory==active_directory)return;
    active_directory=directory;
    asm volatile("mov %0,%%cr3"::"r"(directory):"memory");
}
bool paging_create_address_space(AddressSpace* s){
    if(!s||!enabled)return false;
    s->directory=0;
    for(u32 i=0;i<256u;++i)s->tables[i]=0;
    s->directory=pmm_alloc_pages(1);
    if(!s->directory)return false;
    zero_page(s->directory);
    u32* pd=(u32*)s->directory;
    for(u32 i=0;i<256u;++i)pd[i]=kernel_directory[i];
    // MMIO mappings are supervisor-only and shared by every address space.
    pd[MMIO_PDE]=kernel_directory[MMIO_PDE];
    return true;
}
void paging_destroy_address_space(AddressSpace* s){
    if(!s)return;
    if(s->directory&&active_directory==s->directory)paging_switch(paging_kernel_directory());
    for(u32 i=0;i<256u;++i){
        if(s->tables[i])pmm_free_pages(s->tables[i],1);
        s->tables[i]=0;
    }
    if(s->directory)pmm_free_pages(s->directory,1);
    s->directory=0;
}
bool paging_map_user_flags(AddressSpace* s,u32 va,u32 pa,bool writable){
    if(!s||!s->directory||!valid_user_va(va)||(va&(PAGE_SIZE-1u))||(pa&(PAGE_SIZE-1u)))return false;
    const u32 pde=va>>22,slot=pde-USER_FIRST_PDE;
    if(pde>USER_LAST_PDE)return false;
    if(!s->tables[slot]){
        const u32 table=pmm_alloc_pages(1);
        if(!table)return false;
        zero_page(table);
        s->tables[slot]=table;
        ((u32*)s->directory)[pde]=table|PAGE_PRESENT|PAGE_WRITABLE|PAGE_USER;
    }
    u32* pt=(u32*)s->tables[slot];
    const u32 index=(va>>12)&0x3FFu;
    if(pt[index]&PAGE_PRESENT)return false;
    pt[index]=pa|PAGE_PRESENT|PAGE_USER|(writable?PAGE_WRITABLE:0u);
    if(active_directory==s->directory)invalidate(va);
    return true;
}
bool paging_map_user(AddressSpace* s,u32 va,u32 pa){return paging_map_user_flags(s,va,pa,true);}
bool paging_unmap_user(AddressSpace* s,u32 va,u32* pa){
    if(!s||(va&(PAGE_SIZE-1u)))return false;
    u32* pt=0;if(!locate_page_table(s,va,&pt))return false;
    const u32 index=(va>>12)&0x3FFu;
    if(!(pt[index]&PAGE_PRESENT))return false;
    if(pa)*pa=pt[index]&0xFFFFF000u;
    pt[index]=0;
    if(active_directory==s->directory)invalidate(va);
    return true;
}
bool paging_user_query(u32 directory,u32 va,u32* physical,bool* writable){
    if(!directory||!valid_user_va(va))return false;
    u32* pd=(u32*)directory;const u32 pde=pd[va>>22];
    if((pde&(PAGE_PRESENT|PAGE_USER))!=(PAGE_PRESENT|PAGE_USER)||(pde&PAGE_LARGE))return false;
    u32* pt=(u32*)(pde&0xFFFFF000u);const u32 pte=pt[(va>>12)&0x3FFu];
    if((pte&(PAGE_PRESENT|PAGE_USER))!=(PAGE_PRESENT|PAGE_USER))return false;
    if(physical)*physical=(pte&0xFFFFF000u)|(va&(PAGE_SIZE-1u));
    if(writable)*writable=(pte&PAGE_WRITABLE)!=0;
    return true;
}
bool paging_user_access(u32 directory,u32 va){return paging_user_query(directory,va,0,0);}
bool paging_user_range(u32 directory,u32 va,u32 length){
    if(!length)return true;
    if(va>0xFFFFFFFFu-(length-1u))return false;
    const u32 end=va+length-1u;
    for(u32 page=va&0xFFFFF000u;;page+=PAGE_SIZE){
        if(!paging_user_access(directory,page))return false;
        if(page==(end&0xFFFFF000u))break;
        if(page>0xFFFFEFFFu)return false;
    }
    return true;
}
bool paging_copy_from_user(u32 directory,void* destination,u32 source,u32 length){
    if(!destination||!paging_user_range(directory,source,length))return false;
    u8* out=(u8*)destination;u32 copied=0;
    while(copied<length){
        u32 physical=0;if(!paging_user_query(directory,source+copied,&physical,0))return false;
        u32 chunk=PAGE_SIZE-(physical&(PAGE_SIZE-1u));if(chunk>length-copied)chunk=length-copied;
        const u8* in=(const u8*)physical;for(u32 i=0;i<chunk;++i)out[copied+i]=in[i];
        copied+=chunk;
    }
    return true;
}
bool paging_copy_to_user(u32 directory,u32 destination,const void* source,u32 length){
    if(!source||!paging_user_range(directory,destination,length))return false;
    const u8* in=(const u8*)source;u32 copied=0;
    while(copied<length){
        u32 physical=0;bool writable=false;
        if(!paging_user_query(directory,destination+copied,&physical,&writable)||!writable)return false;
        u32 chunk=PAGE_SIZE-(physical&(PAGE_SIZE-1u));if(chunk>length-copied)chunk=length-copied;
        u8* out=(u8*)physical;for(u32 i=0;i<chunk;++i)out[i]=in[copied+i];
        copied+=chunk;
    }
    return true;
}
