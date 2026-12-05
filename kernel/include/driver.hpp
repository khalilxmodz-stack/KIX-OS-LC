#ifndef KIX_DRIVER_HPP
#define KIX_DRIVER_HPP
#include "types.hpp"
typedef bool (*DriverStartFunction)();
void driver_manager_init();
bool driver_register(const char* name, const char* category, DriverStartFunction start);
void driver_start_all();
void driver_list();
#endif
