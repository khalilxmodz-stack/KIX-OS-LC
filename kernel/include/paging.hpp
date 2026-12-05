#ifndef KIX_PAGING_HPP
#define KIX_PAGING_HPP
#include "types.hpp"
struct AddressSpace { u32 directory, code_table, heap_table, stack_table; };
bool paging_init();
bool paging_is_enabled();
u32 paging_kernel_directory();
void paging_switch(u32 directory);
bool paging_create_address_space(AddressSpace* space);
void paging_destroy_address_space(AddressSpace* space);
bool paging_map_user(AddressSpace* space, u32 virtual_address, u32 physical_address);
bool paging_unmap_user(AddressSpace* space, u32 virtual_address, u32* physical_address);
bool paging_user_access(u32 directory, u32 virtual_address);
#endif
