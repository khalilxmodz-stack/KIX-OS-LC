#ifndef KIX_RTL8139_HPP
#define KIX_RTL8139_HPP
#include "types.hpp"
bool rtl8139_init();
bool rtl8139_shutdown();
bool rtl8139_shutdown();
bool rtl8139_ready();
bool rtl8139_send(const u8* frame,u32 length);
void rtl8139_poll();
const u8* rtl8139_mac();
u32 rtl8139_rx_packets();
u32 rtl8139_rx_errors();
u32 rtl8139_tx_packets();
u32 rtl8139_tx_errors();
u8 rtl8139_command_status();
u16 rtl8139_rx_buffer_address();
u16 rtl8139_interrupt_status();
u32 rtl8139_rx_config();
u32 rtl8139_rx_missed();
u32 rtl8139_poll_calls();
u32 rtl8139_poll_empty();
u32 rtl8139_rx_cursor();
u16 rtl8139_last_rx_status();
u16 rtl8139_last_rx_size();
#endif
