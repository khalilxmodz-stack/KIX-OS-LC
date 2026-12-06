#include "ethernet.hpp"
#include "rtl8139.hpp"
#include "e1000.hpp"
namespace {
enum ActiveNic{NIC_NONE=0,NIC_RTL8139=1,NIC_E1000=2};
ActiveNic active=NIC_NONE;
}
bool ethernet_init(){
 if(active!=NIC_NONE)return ethernet_ready();
 if(!rtl8139_shutdown()||!e1000_shutdown())return false;
 if(rtl8139_init()){active=NIC_RTL8139;return true;}
 if(!rtl8139_shutdown())return false;
 if(e1000_init()){active=NIC_E1000;return true;}
 if(!e1000_shutdown())return false;
 return false;
}
bool ethernet_shutdown(){
 const bool rtl_stopped=rtl8139_shutdown();
 const bool e1000_stopped=e1000_shutdown();
 if(!rtl_stopped||!e1000_stopped)return false;
 active=NIC_NONE;return true;
}
bool ethernet_shutdown(){
 if(active==NIC_RTL8139){
  if(!rtl8139_shutdown())return false;
  active=NIC_NONE;return true;
 }
 if(active==NIC_E1000){
  if(!e1000_shutdown())return false;
  active=NIC_NONE;return true;
 }
 return true;
}
bool ethernet_ready(){return active==NIC_RTL8139?rtl8139_ready():active==NIC_E1000?e1000_ready():false;}
bool ethernet_send(const u8* f,u32 n){return active==NIC_RTL8139?rtl8139_send(f,n):active==NIC_E1000?e1000_send(f,n):false;}
void ethernet_poll(){if(active==NIC_RTL8139)rtl8139_poll();else if(active==NIC_E1000)e1000_poll();}
const u8* ethernet_mac(){return active==NIC_RTL8139?rtl8139_mac():active==NIC_E1000?e1000_mac():0;}
const char* ethernet_name(){return active==NIC_RTL8139?"RTL8139 compatible Ethernet":active==NIC_E1000?"Intel PRO/1000 e1000":"none";}
u32 ethernet_rx_packets(){return active==NIC_RTL8139?rtl8139_rx_packets():active==NIC_E1000?e1000_rx_packets():0;}
u32 ethernet_rx_errors(){return active==NIC_RTL8139?rtl8139_rx_errors():active==NIC_E1000?e1000_rx_errors():0;}
u32 ethernet_tx_packets(){return active==NIC_RTL8139?rtl8139_tx_packets():active==NIC_E1000?e1000_tx_packets():0;}
u32 ethernet_tx_errors(){return active==NIC_RTL8139?rtl8139_tx_errors():active==NIC_E1000?e1000_tx_errors():0;}
u8 ethernet_status(){return active==NIC_RTL8139?rtl8139_command_status():active==NIC_E1000?(u8)e1000_status():0;}
u16 ethernet_rx_cursor_value(){return active==NIC_RTL8139?rtl8139_rx_buffer_address():active==NIC_E1000?(u16)e1000_rx_cursor():0;}
u16 ethernet_interrupt_status(){return active==NIC_RTL8139?rtl8139_interrupt_status():0;}
u32 ethernet_rx_config(){return active==NIC_RTL8139?rtl8139_rx_config():active==NIC_E1000?e1000_rx_config():0;}
u32 ethernet_rx_missed(){return active==NIC_RTL8139?rtl8139_rx_missed():0;}
u32 ethernet_poll_calls(){return active==NIC_RTL8139?rtl8139_poll_calls():0;}
u32 ethernet_poll_empty(){return active==NIC_RTL8139?rtl8139_poll_empty():0;}
u32 ethernet_rx_cursor(){return active==NIC_RTL8139?rtl8139_rx_cursor():active==NIC_E1000?e1000_rx_cursor():0;}
u16 ethernet_last_rx_status(){return active==NIC_RTL8139?rtl8139_last_rx_status():0;}
u16 ethernet_last_rx_size(){return active==NIC_RTL8139?rtl8139_last_rx_size():0;}
