#ifndef KIX_RTL8139_HPP
#define KIX_RTL8139_HPP
#include "types.hpp"
bool rtl8139_init();
bool rtl8139_ready();
bool rtl8139_send(const u8* frame,u32 length);
void rtl8139_poll();
const u8* rtl8139_mac();
#endif
