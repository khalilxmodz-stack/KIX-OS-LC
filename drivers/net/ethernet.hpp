#ifndef KIX_ETHERNET_HPP
#define KIX_ETHERNET_HPP
#include "types.hpp"
bool ethernet_init();
bool ethernet_shutdown();
bool ethernet_shutdown();
bool ethernet_ready();
bool ethernet_send(const u8* frame,u32 length);
void ethernet_poll();
const u8* ethernet_mac();
const char* ethernet_name();
u32 ethernet_rx_packets();
u32 ethernet_rx_errors();
u32 ethernet_tx_packets();
u32 ethernet_tx_errors();
u8 ethernet_status();
u16 ethernet_rx_cursor_value();
u16 ethernet_interrupt_status();
u32 ethernet_rx_config();
u32 ethernet_rx_missed();
u32 ethernet_poll_calls();
u32 ethernet_poll_empty();
u32 ethernet_rx_cursor();
u16 ethernet_last_rx_status();
u16 ethernet_last_rx_size();
#endif
