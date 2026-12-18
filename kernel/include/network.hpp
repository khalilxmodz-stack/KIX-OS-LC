#ifndef KIX_NETWORK_HPP
#define KIX_NETWORK_HPP
#include "types.hpp"
bool network_init();
bool network_ready();
void network_poll();
void network_command(char* arguments);
void network_receive_frame(const u8* frame,u32 length);
#endif
