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
bool memory_heap_validate();
bool memory_heap_self_test();
u32 pmm_alloc_pages(u32 count);
u32 pmm_alloc_user_pages(u32 owner, u32 count);
bool pmm_register_user_owner(u32 owner);
bool pmm_user_owner_is_registered(u32 owner);
bool pmm_page_is_user_owned(u32 address, u32 owner);
u32 pmm_page_user_owner(u32 address);
bool pmm_validate_user_pages(u32 address, u32 count, u32 owner);
bool pmm_free_user_pages(u32 address, u32 count, u32 owner);
bool pmm_free_user_frames(const u32* addresses,u32 count,u32 owner);
u32 pmm_free_user_pages_by_owner(u32 owner);
u32 pmm_user_owner_page_count(u32 owner);
bool pmm_user_owner_is_clean(u32 owner);
bool pmm_page_is_allocated(u32 address);
bool pmm_range_is_allocated(u32 address, u32 count);
bool pmm_free_pages(u32 address, u32 count);
bool pmm_free_frames(const u32* addresses,u32 count);
enum PmmFaultOperation { PMM_FAULT_ALLOC=1u, PMM_FAULT_FREE=2u };
void pmm_test_inject_failure(u32 operation,u32 successful_calls_before_failure);
void pmm_test_clear_failures();
bool memory_self_test();
void* kmalloc(u32 size);
void kfree(void* pointer);
void* memory_program_acquire(u32 required_size);
void memory_program_release();
u32 memory_program_capacity();
#endif
