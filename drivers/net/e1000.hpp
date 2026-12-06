#ifndef KIX_E1000_HPP
#define KIX_E1000_HPP
#include "types.hpp"
bool e1000_init();
bool e1000_shutdown();
bool e1000_shutdown();
bool e1000_ready();
bool e1000_send(const u8* frame,u32 length);
void e1000_poll();
const u8* e1000_mac();
u32 e1000_rx_packets();
u32 e1000_rx_errors();
u32 e1000_tx_packets();
u32 e1000_tx_errors();
u32 e1000_status();
u32 e1000_rx_cursor();
u32 e1000_rx_config();
#endif
