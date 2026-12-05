#ifndef KIX_MEMORY_HPP
#define KIX_MEMORY_HPP
#include "types.hpp"
void memory_init(u32 multiboot_info_address);
bool memory_is_ready();
u32 memory_free_pages();
u32 memory_total_pages();
u32 memory_used_pages();
u32 memory_heap_reserved_bytes();
u32 memory_heap_used_bytes();
u32 pmm_alloc_pages(u32 count);
bool pmm_page_is_allocated(u32 address);
bool pmm_range_is_allocated(u32 address, u32 count);
void pmm_free_pages(u32 address, u32 count);
void* kmalloc(u32 size);
void kfree(void* pointer);
void* memory_program_acquire(u32 required_size);
void memory_program_release();
u32 memory_program_capacity();
#endif
