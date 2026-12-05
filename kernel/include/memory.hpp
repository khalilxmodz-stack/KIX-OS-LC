#ifndef KIX_MEMORY_HPP
#define KIX_MEMORY_HPP

#include "types.hpp"

void memory_init(u32 multiboot_info_address);
u32 memory_free_pages();
u32 memory_total_pages();
u32 memory_used_pages();
u32 pmm_alloc_pages(u32 count);
void pmm_free_pages(u32 address, u32 count);
void* kmalloc(u32 size);
void kfree(void* pointer);

#endif
