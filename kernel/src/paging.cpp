#include "paging.hpp"
#include "memory.hpp"
#include "resource.hpp"
namespace {
const u32 PAGE_SIZE=4096u, PAGE_PRESENT=0x001u, PAGE_WRITABLE=0x002u, PAGE_USER=0x004u, PAGE_LARGE=0x080u;
const u32 USER_FIRST_PDE=256u, USER_LAST_PDE=511u, MMIO_PDE=768u, MMIO_BASE=0xC0000000u;
u32 kernel_directory[1024] __attribute__((aligned(4096)));
u32 active_directory=0,mmio_page_table=0,mmio_pages_used=0;
ResourceHandle mmio_page_table_resource=0;
bool enabled=false;
void zero_page(u32 address){u32* words=(u32*)address;for(u32 i=0;i<1024u;++i)words[i]=0;}
void invalidate(u32 address){asm volatile("invlpg (%0)"::"r"(address):"memory");}
bool valid_user_va(u32 va){return va>=0x40000000u&&va<0x80000000u;}
bool locate_page_table(const AddressSpace* s,u32 va,u32** table){
    if(!s||!s->directory||!pmm_user_owner_is_registered(s->owner)||!pmm_page_is_allocated(s->directory)||
       pmm_page_user_owner(s->directory)!=0u||!valid_user_va(va))return false;
    const u32 pde=va>>22;
    if(pde<USER_FIRST_PDE||pde>USER_LAST_PDE)return false;
    const u32 slot=pde-USER_FIRST_PDE;
    const u32 table_address=s->tables[slot];
    if(!table_address||!pmm_page_is_allocated(table_address)||pmm_page_user_owner(table_address)!=0u)return false;
    const u32 pde_entry=((u32*)s->directory)[pde];
    if((pde_entry&(PAGE_PRESENT|PAGE_USER))!=(PAGE_PRESENT|PAGE_USER)||
       (pde_entry&PAGE_LARGE)||(pde_entry&0xFFFFF000u)!=table_address)return false;
    *table=(u32*)table_address;
    return true;
}
}
bool paging_init(){
    for(u32 i=0;i<1024u;++i)kernel_directory[i]=0;
    for(u32 i=0;i<256u;++i)kernel_directory[i]=(i*0x00400000u)|PAGE_PRESENT|PAGE_WRITABLE|PAGE_LARGE;
    mmio_page_table=pmm_alloc_pages(1u);mmio_pages_used=0;
    if(!mmio_page_table)return false;
    zero_page(mmio_page_table);
    mmio_page_table_resource=resource_create(0xFFFFFFFEu,RESOURCE_TYPE_PAGE_SET,
                                             &mmio_page_table,sizeof(mmio_page_table),0);
    if(!mmio_page_table_resource){
        pmm_free_pages(mmio_page_table,1u);mmio_page_table=0;return false;
    }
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
    u32* table=(u32*)mmio_page_table;
    u32 first=1024u;
    for(u32 candidate=0;candidate+pages<=1024u;++candidate){
        bool available=true;
        for(u32 i=0;i<pages;++i)if(table[candidate+i]&PAGE_PRESENT){available=false;break;}
        if(available){first=candidate;break;}
    }
    if(first==1024u)return false;
    const u32 virtual_base=MMIO_BASE+first*PAGE_SIZE;
    for(u32 i=0;i<pages;++i){
        table[first+i]=(physical_base+i*PAGE_SIZE)|PAGE_PRESENT|PAGE_WRITABLE|0x010u|0x008u;
        invalidate(virtual_base+i*PAGE_SIZE);
    }
    if(first+pages>mmio_pages_used)mmio_pages_used=first+pages;
    if(virtual_address)*virtual_address=virtual_base+offset;
    return true;
}
bool paging_unmap_mmio(u32 virtual_address,u32 length){
    if(!enabled||!mmio_page_table||!length||virtual_address<MMIO_BASE)return false;
    const u32 relative=virtual_address-MMIO_BASE;
    if(relative>=0x00400000u)return false;
    const u32 offset=relative&(PAGE_SIZE-1u);
    if(length>0x00400000u-offset)return false;
    const u32 pages=(offset+length+PAGE_SIZE-1u)/PAGE_SIZE;
    const u32 first=relative>>12;
    if(!pages||first>=1024u||pages>1024u-first||first+pages>mmio_pages_used)return false;
    u32* table=(u32*)mmio_page_table;
    for(u32 i=0;i<pages;++i)
        if(!(table[first+i]&PAGE_PRESENT)||(table[first+i]&PAGE_USER))return false;
    for(u32 i=0;i<pages;++i){table[first+i]=0u;invalidate(MMIO_BASE+(first+i)*PAGE_SIZE);}
    while(mmio_pages_used&&!(table[mmio_pages_used-1u]&PAGE_PRESENT))--mmio_pages_used;
    return true;
}

u32 paging_kernel_directory(){return(u32)kernel_directory;}
u32 paging_active_directory(){return active_directory;}
void paging_switch(u32 directory){
    if(!directory||directory==active_directory)return;
    if(directory!=(u32)kernel_directory&&
       ((directory&(PAGE_SIZE-1u))||!pmm_page_is_allocated(directory)||pmm_page_user_owner(directory)!=0u))return;
    active_directory=directory;
    asm volatile("mov %0,%%cr3"::"r"(directory):"memory");
}
bool paging_create_address_space(AddressSpace* s,u32 owner){
    if(!s||!enabled||!pmm_register_user_owner(owner))return false;
    s->directory=0;s->owner=owner;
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
bool paging_destroy_address_space(AddressSpace* s){
    if(!s)return false;
    if(!s->directory){
        for(u32 i=0;i<256u;++i)if(s->tables[i])return false;
        s->owner=0;return true;
    }
    const u32 directory=s->directory;
    if(directory==(u32)kernel_directory||(directory&(PAGE_SIZE-1u))||!pmm_user_owner_is_registered(s->owner)||
       !pmm_page_is_allocated(directory)||pmm_page_user_owner(directory)!=0u)return false;
    if(active_directory==directory)paging_switch(paging_kernel_directory());
    if(active_directory==directory)return false;
    const u32* pd=(const u32*)directory;
    u32 release_frames[257];u32 release_count=0;
    // Hardware updates Accessed on every present PDE and Dirty on large-page PDEs.
    const u32 hardware_large_page_bits=0x60u,hardware_table_accessed_bit=0x20u;
    for(u32 i=0;i<256u;++i)
        if((pd[i]&~hardware_large_page_bits)!=(kernel_directory[i]&~hardware_large_page_bits))return false;
    if((pd[MMIO_PDE]&~hardware_table_accessed_bit)!=(kernel_directory[MMIO_PDE]&~hardware_table_accessed_bit))return false;
    for(u32 i=512u;i<1024u;++i)if(i!=MMIO_PDE&&pd[i])return false;
    for(u32 slot=0;slot<256u;++slot){
        const u32 table=s->tables[slot],entry=pd[USER_FIRST_PDE+slot];
        if(!table){if(entry)return false;continue;}
        if((table&(PAGE_SIZE-1u))||!pmm_page_is_allocated(table)||pmm_page_user_owner(table)!=0u||
           (entry&(PAGE_PRESENT|PAGE_USER))!=(PAGE_PRESENT|PAGE_USER)||(entry&PAGE_LARGE)||
           (entry&0xFFFFF000u)!=table)return false;
        for(u32 prior=0;prior<slot;++prior)if(s->tables[prior]==table)return false;
        release_frames[release_count++]=table;
        const u32* pt=(const u32*)table;
        for(u32 index=0;index<1024u;++index){
            const u32 pte=pt[index];
            if(!pte)continue;
            if((pte&(PAGE_PRESENT|PAGE_USER))!=(PAGE_PRESENT|PAGE_USER)||
               !pmm_page_is_user_owned(pte&0xFFFFF000u,s->owner))return false;
        }
    }
    release_frames[release_count++]=directory;
    if(!pmm_free_frames(release_frames,release_count))return false;
    for(u32 slot=0;slot<256u;++slot)s->tables[slot]=0;
    s->directory=0;s->owner=0;return true;
}
bool paging_map_user_flags(AddressSpace* s,u32 va,u32 pa,bool writable){
    if(!s||!s->directory||!pmm_user_owner_is_registered(s->owner)||!valid_user_va(va)||(va&(PAGE_SIZE-1u))||
       (pa&(PAGE_SIZE-1u))||!pmm_page_is_allocated(s->directory)||
       pmm_page_user_owner(s->directory)!=0u||!pmm_page_is_user_owned(pa,s->owner))return false;
    const u32 pde=va>>22,slot=pde-USER_FIRST_PDE;
    if(pde>USER_LAST_PDE)return false;
    const u32 existing_pde=((u32*)s->directory)[pde];
    if(!s->tables[slot]){
        if(existing_pde)return false;
        const u32 table=pmm_alloc_pages(1);
        if(!table)return false;
        zero_page(table);
        s->tables[slot]=table;
        ((u32*)s->directory)[pde]=table|PAGE_PRESENT|PAGE_WRITABLE|PAGE_USER;
    }else{
        const u32 table_address=s->tables[slot];
        const u32 pde_entry=existing_pde;
        if(!pmm_page_is_allocated(table_address)||pmm_page_user_owner(table_address)!=0u||
           (pde_entry&(PAGE_PRESENT|PAGE_USER))!=(PAGE_PRESENT|PAGE_USER)||
           (pde_entry&PAGE_LARGE)||(pde_entry&0xFFFFF000u)!=table_address)return false;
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
    if((pt[index]&(PAGE_PRESENT|PAGE_USER))!=(PAGE_PRESENT|PAGE_USER))return false;
    const u32 original_entry=pt[index];
    const u32 frame=original_entry&0xFFFFF000u;
    if(!pmm_page_is_user_owned(frame,s->owner))return false;
    if(pa)*pa=frame;
    pt[index]=0;
    bool empty=true;
    for(u32 i=0;i<1024u;++i)if(pt[i]&PAGE_PRESENT){empty=false;break;}
    if(empty){
        const u32 pde=va>>22,slot=pde-USER_FIRST_PDE;
        const u32 table_address=s->tables[slot];
        ((u32*)s->directory)[pde]=0;
        s->tables[slot]=0;
        if(active_directory==s->directory){
            asm volatile("mov %0,%%cr3"::"r"(active_directory):"memory");
        }
        if(!pmm_free_pages(table_address,1u)){
            s->tables[slot]=table_address;
            pt[index]=original_entry;
            ((u32*)s->directory)[pde]=table_address|PAGE_PRESENT|PAGE_WRITABLE|PAGE_USER;
            if(active_directory==s->directory)
                asm volatile("mov %0,%%cr3"::"r"(active_directory):"memory");
            return false;
        }
    }else if(active_directory==s->directory)invalidate(va);
    return true;
}
bool paging_user_query(const AddressSpace* s,u32 va,u32* physical,bool* writable){
    if(!s||!s->directory||!pmm_user_owner_is_registered(s->owner)||!valid_user_va(va)||(s->directory&(PAGE_SIZE-1u))||
       !pmm_page_is_allocated(s->directory)||pmm_page_user_owner(s->directory)!=0u)return false;
    const u32 pde=((u32*)s->directory)[va>>22];
    if((pde&(PAGE_PRESENT|PAGE_USER))!=(PAGE_PRESENT|PAGE_USER)||(pde&PAGE_LARGE))return false;
    const u32 table_address=pde&0xFFFFF000u;
    const u32 slot=(va>>22)-USER_FIRST_PDE;
    if(s->tables[slot]!=table_address||!pmm_page_is_allocated(table_address)||pmm_page_user_owner(table_address)!=0u)return false;
    const u32* pt=(const u32*)table_address;
    const u32 pte=pt[(va>>12)&0x3FFu];
    if((pte&(PAGE_PRESENT|PAGE_USER))!=(PAGE_PRESENT|PAGE_USER))return false;
    const u32 frame=pte&0xFFFFF000u;
    if(!pmm_page_is_user_owned(frame,s->owner))return false;
    if(physical)*physical=frame|(va&(PAGE_SIZE-1u));
    if(writable)*writable=(pte&PAGE_WRITABLE)!=0;
    return true;
}
bool paging_user_access(const AddressSpace* s,u32 va){return paging_user_query(s,va,0,0);}
bool paging_user_range(const AddressSpace* s,u32 va,u32 length){
    if(!s||!s->directory||!s->owner)return false;
    if(!length)return true;
    if(va>0xFFFFFFFFu-(length-1u))return false;
    const u32 end=va+length-1u;
    for(u32 page=va&0xFFFFF000u;;page+=PAGE_SIZE){
        if(!paging_user_access(s,page))return false;
        if(page==(end&0xFFFFF000u))break;
        if(page>0xFFFFEFFFu)return false;
    }
    return true;
}
bool paging_copy_from_user(const AddressSpace* s,void* destination,u32 source,u32 length){
    if(!destination||!paging_user_range(s,source,length))return false;
    u8* out=(u8*)destination;u32 copied=0;
    while(copied<length){
        u32 physical=0;if(!paging_user_query(s,source+copied,&physical,0))return false;
        u32 chunk=PAGE_SIZE-(physical&(PAGE_SIZE-1u));if(chunk>length-copied)chunk=length-copied;
        const u8* in=(const u8*)physical;for(u32 i=0;i<chunk;++i)out[copied+i]=in[i];
        copied+=chunk;
    }
    return true;
}
bool paging_copy_to_user(const AddressSpace* s,u32 destination,const void* source,u32 length){
    if(!source||!paging_user_range(s,destination,length))return false;
    if(!length)return true;
    const u32 end=destination+length-1u;
    for(u32 page=destination&0xFFFFF000u;;page+=PAGE_SIZE){
        bool writable=false;
        if(!paging_user_query(s,page,0,&writable)||!writable)return false;
        if(page==(end&0xFFFFF000u))break;
    }
    const u8* in=(const u8*)source;u32 copied=0;
    while(copied<length){
        u32 physical=0;bool writable=false;
        if(!paging_user_query(s,destination+copied,&physical,&writable)||!writable)return false;
        u32 chunk=PAGE_SIZE-(physical&(PAGE_SIZE-1u));if(chunk>length-copied)chunk=length-copied;
        u8* out=(u8*)physical;for(u32 i=0;i<chunk;++i)out[i]=in[copied+i];
        copied+=chunk;
    }
    return true;
}

bool paging_self_test(){
    const u32 initial_free=memory_free_pages();
    const u32 first_va=0x40000000u,owner_a=0x000001FAu,owner_b=0x000001FBu;
    AddressSpace first_space={},second_space={};
    u32 frames[3]={0,0,0},first_table=0,second_table=0,physical=0;
    bool mapped[3]={false,false,false},passed=false,writable=true;
    u8 copied[2]={0,0},replacement=0xA7u;
    if(!enabled)goto cleanup;
    {
        const u32 mmio_baseline=mmio_pages_used;u32 mapped_mmio=0;
        if(!paging_map_mmio(0xFEC00080u,0x1800u,&mapped_mmio)||
           !paging_unmap_mmio(mapped_mmio,0x1800u)||mmio_pages_used!=mmio_baseline||
           paging_unmap_mmio(mapped_mmio,0x1800u))goto cleanup;
    }
    if(!paging_create_address_space(&first_space,owner_a))goto cleanup;
    if(!paging_create_address_space(&second_space,owner_b))goto cleanup;
    frames[0]=pmm_alloc_user_pages(owner_a,1u);
    frames[1]=pmm_alloc_user_pages(owner_a,1u);
    frames[2]=pmm_alloc_user_pages(owner_b,1u);
    if(!frames[0]||!frames[1]||!frames[2])goto cleanup;
    if(pmm_free_user_pages(frames[0],1u,owner_b))goto cleanup;
    ((u8*)frames[0])[PAGE_SIZE-1u]=0x3Cu;
    ((u8*)frames[1])[0]=0xC3u;
    ((u8*)frames[2])[0]=0x5Au;
    if(paging_map_user_flags(&first_space,first_va+2u*PAGE_SIZE,first_space.directory,true)||
       paging_map_user_flags(&first_space,first_va+2u*PAGE_SIZE,0x00001000u,true)||
       paging_map_user_flags(&first_space,first_va+2u*PAGE_SIZE,0xC0000000u,true)||
       first_space.tables[0])goto cleanup;
    {
        const u32 free_before=memory_free_pages();
        pmm_test_inject_failure(PMM_FAULT_ALLOC,0u);
        if(paging_map_user_flags(&first_space,first_va+2u*PAGE_SIZE,frames[0],true)||
           first_space.tables[0]||((u32*)first_space.directory)[USER_FIRST_PDE]||memory_free_pages()!=free_before)goto cleanup;
        pmm_test_clear_failures();
    }
    if(paging_map_user_flags(&second_space,first_va+PAGE_SIZE,frames[1],true))goto cleanup;
    pmm_free_pages(frames[0],1u);
    if(!pmm_page_is_allocated(frames[0])||pmm_page_user_owner(frames[0])!=owner_a)goto cleanup;
    if(!paging_map_user_flags(&first_space,first_va,frames[0],false))goto cleanup;
    mapped[0]=true;first_table=first_space.tables[0];
    if(!first_table||!pmm_page_is_allocated(first_table))goto cleanup;
    if(!paging_map_user_flags(&first_space,first_va+PAGE_SIZE,frames[1],true))goto cleanup;
    mapped[1]=true;
    if(!paging_map_user_flags(&second_space,first_va,frames[2],true))goto cleanup;
    mapped[2]=true;second_table=second_space.tables[0];
    if(!second_table||second_table==first_table)goto cleanup;
    if(!paging_user_query(&first_space,first_va,&physical,&writable)||physical!=frames[0]||writable)goto cleanup;
    if(!paging_user_query(&first_space,first_va+PAGE_SIZE,&physical,&writable)||physical!=frames[1]||!writable)goto cleanup;
    if(!paging_user_query(&second_space,first_va,&physical,&writable)||physical!=frames[2]||!writable)goto cleanup;
    if(paging_user_access(&second_space,first_va+PAGE_SIZE))goto cleanup;
    if(!paging_user_range(&first_space,first_va,2u*PAGE_SIZE)||paging_user_range(&first_space,first_va,3u*PAGE_SIZE))goto cleanup;
    if(!paging_copy_from_user(&first_space,copied,first_va+PAGE_SIZE-1u,2u)||copied[0]!=0x3Cu||copied[1]!=0xC3u)goto cleanup;
    if(paging_copy_to_user(&first_space,first_va,&replacement,1u))goto cleanup;
    if(!paging_copy_to_user(&first_space,first_va+PAGE_SIZE,&replacement,1u)||((u8*)frames[1])[0]!=replacement)goto cleanup;
    if(!paging_copy_from_user(&second_space,copied,first_va,1u)||copied[0]!=0x5Au)goto cleanup;
    ((u32*)first_table)[(first_va>>12)&0x3FFu]=0x00001000u|PAGE_PRESENT|PAGE_USER;
    if(paging_user_access(&first_space,first_va))goto cleanup;
    ((u32*)first_table)[(first_va>>12)&0x3FFu]=frames[0]|PAGE_PRESENT|PAGE_USER;
    if(!paging_unmap_user(&first_space,first_va,&physical)||physical!=frames[0])goto cleanup;
    mapped[0]=false;
    if(!pmm_free_user_pages(frames[0],1u,owner_a))goto cleanup;
    if(pmm_free_user_pages(frames[0],1u,owner_a))goto cleanup;
    if(!first_space.tables[0]||!pmm_page_is_allocated(first_table))goto cleanup;
    if(!paging_unmap_user(&first_space,first_va+PAGE_SIZE,0))goto cleanup;
    mapped[1]=false;
    if(first_space.tables[0]||pmm_page_is_allocated(first_table))goto cleanup;
    {
        const u32 free_before=memory_free_pages();
        pmm_test_inject_failure(PMM_FAULT_FREE,0u);
        if(paging_unmap_user(&second_space,first_va,0)||
           !paging_user_access(&second_space,first_va)||memory_free_pages()!=free_before)goto cleanup;
        pmm_test_clear_failures();
    }
    if(!paging_unmap_user(&second_space,first_va,0))goto cleanup;
    mapped[2]=false;
    if(second_space.tables[0]||pmm_page_is_allocated(second_table))goto cleanup;
    {
        const u32 owner_c=0x000001FCu;AddressSpace transactional={};u32 owned[2]={0,0};
        if(!paging_create_address_space(&transactional,owner_c))goto cleanup;
        owned[0]=pmm_alloc_user_pages(owner_c,1u);owned[1]=pmm_alloc_user_pages(owner_c,1u);
        if(!owned[0]||!owned[1]||!paging_map_user(&transactional,first_va,owned[0])||
           !paging_map_user(&transactional,first_va+0x00400000u,owned[1])){
            pmm_test_clear_failures();
            if(transactional.directory)paging_destroy_address_space(&transactional);
            pmm_free_user_pages_by_owner(owner_c);goto cleanup;
        }
        const u32 saved_directory=transactional.directory,saved_table0=transactional.tables[0],saved_table1=transactional.tables[1];
        const u32 free_before=memory_free_pages();
        pmm_test_inject_failure(PMM_FAULT_FREE,0u);
        if(paging_destroy_address_space(&transactional)||transactional.directory!=saved_directory||
           transactional.tables[0]!=saved_table0||transactional.tables[1]!=saved_table1||
           !pmm_page_is_allocated(saved_directory)||!pmm_page_is_allocated(saved_table0)||
           !pmm_page_is_allocated(saved_table1)||memory_free_pages()!=free_before){
            pmm_test_clear_failures();goto cleanup;
        }
        pmm_test_clear_failures();
        if(!paging_destroy_address_space(&transactional)||transactional.directory||
           transactional.tables[0]||transactional.tables[1])goto cleanup;
        if(pmm_free_user_pages_by_owner(owner_c)!=2u||!pmm_user_owner_is_clean(owner_c))goto cleanup;
    }
    passed=true;
cleanup:
    pmm_test_clear_failures();
    if(mapped[0])paging_unmap_user(&first_space,first_va,0);
    if(mapped[1])paging_unmap_user(&first_space,first_va+PAGE_SIZE,0);
    if(mapped[2])paging_unmap_user(&second_space,first_va,0);
    if(first_space.directory)paging_destroy_address_space(&first_space);
    if(second_space.directory)paging_destroy_address_space(&second_space);
    pmm_free_user_pages_by_owner(owner_a);pmm_free_user_pages_by_owner(owner_b);
    const bool owners_clean=pmm_user_owner_is_clean(owner_a)&&pmm_user_owner_is_clean(owner_b);
    return passed&&owners_clean&&memory_free_pages()==initial_free;
}
