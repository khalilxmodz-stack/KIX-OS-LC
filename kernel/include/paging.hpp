#ifndef KIX_PAGING_HPP
#define KIX_PAGING_HPP
#include "types.hpp"
struct AddressSpace {
    u32 directory;
    u32 owner;
    u32 tables[256];
};
bool paging_init();
bool paging_map_mmio(u32 physical_address,u32 length,u32* virtual_address);
bool paging_unmap_mmio(u32 virtual_address,u32 length);
bool paging_is_enabled();
u32 paging_kernel_directory();
u32 paging_active_directory();
void paging_switch(u32 directory);
bool paging_create_address_space(AddressSpace* space, u32 owner);
bool paging_destroy_address_space(AddressSpace* space);
bool paging_map_user(AddressSpace* space, u32 virtual_address, u32 physical_address);
bool paging_map_user_flags(AddressSpace* space, u32 virtual_address, u32 physical_address, bool writable);
bool paging_unmap_user(AddressSpace* space, u32 virtual_address, u32* physical_address);
bool paging_user_query(const AddressSpace* space, u32 virtual_address, u32* physical_address, bool* writable);
bool paging_user_access(const AddressSpace* space, u32 virtual_address);
bool paging_user_range(const AddressSpace* space, u32 virtual_address, u32 length);
bool paging_copy_from_user(const AddressSpace* space, void* destination, u32 source, u32 length);
bool paging_copy_to_user(const AddressSpace* space, u32 destination, const void* source, u32 length);
bool paging_self_test();
#endif
