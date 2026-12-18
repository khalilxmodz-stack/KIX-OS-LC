#ifndef KIX_SERVICE_HPP
#define KIX_SERVICE_HPP
#include "types.hpp"
typedef bool (*ServiceStartFunction)();
typedef void (*ServiceStopFunction)();
void service_manager_init();
bool service_register(const char* name, ServiceStartFunction start, ServiceStopFunction stop, bool essential, bool autostart);
bool service_start(const char* name);
bool service_stop(const char* name);
void service_list();
void service_timer_tick();
u32 service_uptime_seconds();
u32 service_uptime_ticks();
#endif
