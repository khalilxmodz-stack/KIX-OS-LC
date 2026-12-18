#ifndef KIX_DRIVER_HPP
#define KIX_DRIVER_HPP
#include "types.hpp"
typedef bool (*DriverProbeFunction)();
typedef bool (*DriverStartFunction)();
typedef bool (*DriverStopFunction)();
void driver_manager_init();
void storage_driver_init();
bool driver_register(const char* name, const char* category, DriverStartFunction start);
bool driver_register_ex(const char* name, const char* category, DriverProbeFunction probe,
                        DriverStartFunction start, DriverStopFunction stop);
bool driver_unregister(const char* name);
bool driver_start(const char* name);
bool driver_stop(const char* name);
bool driver_recover(const char* name);
void driver_start_all();
void driver_list();
u32 driver_resource_alloc_pages(u32 pages);
bool driver_resource_free_pages(u32 address,u32 pages);
bool driver_resource_map_mmio(u32 physical_address,u32 length,u32* virtual_address);
bool driver_resource_unmap_mmio(u32 virtual_address,u32 length);
bool driver_self_test();
#endif
