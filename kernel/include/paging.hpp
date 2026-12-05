#ifndef KIX_PAGING_HPP
#define KIX_PAGING_HPP
#include "types.hpp"
struct AddressSpace {
    u32 directory;
    u32 tables[256];
};
bool paging_init();
bool paging_map_mmio(u32 physical_address,u32 length,u32* virtual_address);
bool paging_is_enabled();
u32 paging_kernel_directory();
u32 paging_active_directory();
void paging_switch(u32 directory);
bool paging_create_address_space(AddressSpace* space);
void paging_destroy_address_space(AddressSpace* space);
bool paging_map_user(AddressSpace* space, u32 virtual_address, u32 physical_address);
bool paging_map_user_flags(AddressSpace* space, u32 virtual_address, u32 physical_address, bool writable);
bool paging_unmap_user(AddressSpace* space, u32 virtual_address, u32* physical_address);
bool paging_user_query(u32 directory, u32 virtual_address, u32* physical_address, bool* writable);
bool paging_user_access(u32 directory, u32 virtual_address);
bool paging_user_range(u32 directory, u32 virtual_address, u32 length);
bool paging_copy_from_user(u32 directory, void* destination, u32 source, u32 length);
bool paging_copy_to_user(u32 directory, u32 destination, const void* source, u32 length);
bool paging_self_test();
#endif
