#ifndef KIX_AUTH_HPP
#define KIX_AUTH_HPP
#include "types.hpp"
void auth_init();
const char* auth_username();
bool auth_password_configured();
bool auth_boot_lock_enabled();
bool auth_set_username(const char* name);
bool auth_set_password_interactive();
bool auth_lock();
bool auth_boot_unlock();
bool auth_set_boot_lock(bool enabled);
#endif
