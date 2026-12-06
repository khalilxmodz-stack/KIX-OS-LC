#include "rtl8139.hpp"
#include "pci.hpp"
#include "memory.hpp"
#include "console.hpp"
#include "driver.hpp"
extern void network_receive_frame(const u8* frame,u32 length);
namespace {
const u32 RX_RING_SIZE=32768u,RX_ALLOC_PAGES=9u,TX_ALLOC_PAGES=2u,MAX_FRAME=1536u,TX_BUFFER_SIZE=2048u;
u16 io_base=0;u32 rx_memory=0,tx_memory=0,rx_offset=0,tx_slot=0;
u8 mac_address[6];bool ready=false;
PciDevice pci_device={};bool pci_device_valid=false;
u32 rx_packets=0,rx_errors=0,tx_packets=0,tx_errors=0;
u32 poll_calls=0,poll_empty=0,last_hw_write=0;u16 last_rx_status=0,last_rx_size=0;
inline u8 in8(u16 port){u8 v;asm volatile("inb %1,%0":"=a"(v):"Nd"(port):"memory");return v;}
inline u16 in16(u16 port){u16 v;asm volatile("inw %1,%0":"=a"(v):"Nd"(port):"memory");return v;}
inline u32 in32(u16 port){u32 v;asm volatile("inl %1,%0":"=a"(v):"Nd"(port):"memory");return v;}
inline void out8(u16 port,u8 v){asm volatile("outb %0,%1"::"a"(v),"Nd"(port):"memory");}
inline void out16(u16 port,u16 v){asm volatile("outw %0,%1"::"a"(v),"Nd"(port):"memory");}
inline void out32(u16 port,u32 v){asm volatile("outl %0,%1"::"a"(v),"Nd"(port):"memory");}
void copy_ring(u32 offset,u8* destination,u32 length){
 const u8* ring=(const u8*)rx_memory;
 for(u32 i=0;i<length;++i)destination[i]=ring[(offset+i)&(RX_RING_SIZE-1u)];
}
u16 read_ring16(u32 offset){
 const u8* ring=(const u8*)rx_memory;
 return(u16)((u16)ring[offset&(RX_RING_SIZE-1u)]|((u16)ring[(offset+1u)&(RX_RING_SIZE-1u)]<<8));
}
bool reset_chip(){
 out8(io_base+0x37u,0x10u);
 for(u32 i=0;i<1000000u;++i)if(!(in8(io_base+0x37u)&0x10u))return true;
 return false;
}
bool release_dma(){
 bool released=true;
 if(rx_memory){if(driver_resource_free_pages(rx_memory,RX_ALLOC_PAGES))rx_memory=0;else released=false;}
 if(tx_memory){if(driver_resource_free_pages(tx_memory,TX_ALLOC_PAGES))tx_memory=0;else released=false;}
 return released;
}
}
bool rtl8139_init(){
 if(io_base||rx_memory||tx_memory)return false;
 ready=false;io_base=0;pci_device_valid=false;rx_offset=0;tx_slot=0;rx_packets=rx_errors=tx_packets=tx_errors=0;poll_calls=poll_empty=last_hw_write=0;last_rx_status=last_rx_size=0;
 PciDevice device;bool found=false;
 const u16 compatible[][2]={{0x10ECu,0x8139u},{0x1113u,0x1211u},{0x1186u,0x1300u},{0x1259u,0x2503u},{0x10BDu,0x0320u}};
 for(u32 i=0;i<sizeof(compatible)/sizeof(compatible[0]);++i){
  if(pci_find_device(compatible[i][0],compatible[i][1],&device)){found=true;break;}
 }
 if(!found){console_write_line("RTL8139: no supported family device detected.");return false;}
 if(!(device.bars[0]&1u)){console_write_line("RTL8139: BAR0 is not an I/O region.");return false;}
 io_base=(u16)(device.bars[0]&0xFFFCu);if(!io_base)return false;
 pci_device=device;pci_device_valid=true;
 u16 command=(u16)pci_config_read32(&device,0x04u);
 pci_config_write16(&device,0x04u,(u16)(command|0x0005u));
 // CONFIG_1 = 0 exits the low-power state before the global reset.
 out8(io_base+0x52u,0x00u);
 for(u32 i=0;i<10000u;++i)asm volatile("pause");
 if(!reset_chip()){console_write_line("RTL8139: reset timeout.");return false;}
 rx_memory=driver_resource_alloc_pages(RX_ALLOC_PAGES);tx_memory=driver_resource_alloc_pages(TX_ALLOC_PAGES);
 if(!rx_memory||!tx_memory){release_dma();console_write_line("RTL8139: DMA buffer allocation failed.");return false;}
 for(u32 i=0;i<6u;++i)mac_address[i]=in8(io_base+i);
 out32(io_base+0x30u,rx_memory);
 out16(io_base+0x38u,0xFFF0u);
 out32(io_base+0x44u,0x0000108Fu);
 out32(io_base+0x40u,0x03000700u);
 out16(io_base+0x3Cu,0u);
 out8(io_base+0x37u,0x0Cu);
 ready=true;
 console_write_line("RTL8139-family: 10/100 Ethernet adapter ready (polling mode).");
 return true;
}
bool rtl8139_shutdown(){
 if(!io_base){ready=false;rx_memory=tx_memory=0;return true;}
 // Disable RX and TX, then reset before the owner releases DMA memory.
 ready=false;out8(io_base+0x37u,0x00u);
 if(!reset_chip())return false;
 rx_memory=tx_memory=0;rx_offset=tx_slot=0;io_base=0;
 return true;
}
bool rtl8139_shutdown(){
 ready=false;
 if(io_base){
  out8(io_base+0x37u,0u);
  bool engines_disabled=false;
  for(u32 spin=0;spin<1000000u;++spin){
   if(!(in8(io_base+0x37u)&0x0Cu)){engines_disabled=true;break;}
   if(!(spin&0x3FFu))asm volatile("pause");
  }
  if(!engines_disabled||!reset_chip())return false;
 }
 if(pci_device_valid){
  const u16 command=(u16)pci_config_read32(&pci_device,0x04u);
  pci_config_write16(&pci_device,0x04u,(u16)(command&~0x0004u));
 }
 if(!release_dma())return false;
 io_base=0;pci_device_valid=false;return true;
}
bool rtl8139_ready(){return ready;}
u32 rtl8139_rx_packets(){return rx_packets;}
u32 rtl8139_rx_errors(){return rx_errors;}
u32 rtl8139_tx_packets(){return tx_packets;}
u32 rtl8139_tx_errors(){return tx_errors;}
u8 rtl8139_command_status(){return ready?in8(io_base+0x37u):0;}
u16 rtl8139_rx_buffer_address(){return ready?in16((u16)(io_base+0x3Au)):0;}
u16 rtl8139_interrupt_status(){return ready?in16((u16)(io_base+0x3Eu)):0;}
u32 rtl8139_rx_config(){return ready?in32((u16)(io_base+0x44u)):0;}
u32 rtl8139_rx_missed(){return ready?in32((u16)(io_base+0x4Cu)):0;}
u32 rtl8139_poll_calls(){return poll_calls;}
u32 rtl8139_poll_empty(){return poll_empty;}
u32 rtl8139_rx_cursor(){return last_hw_write;}
u16 rtl8139_last_rx_status(){return last_rx_status;}
u16 rtl8139_last_rx_size(){return last_rx_size;}
const u8* rtl8139_mac(){return ready?mac_address:0;}
bool rtl8139_send(const u8* frame,u32 length){
 if(!ready||!frame||length<14u||length>MAX_FRAME)return false;
 const u32 slot=tx_slot++&3u;u8* target=(u8*)(tx_memory+slot*TX_BUFFER_SIZE);
 for(u32 i=0;i<length;++i)target[i]=frame[i];
 out32(io_base+0x20u+slot*4u,tx_memory+slot*TX_BUFFER_SIZE);
 out32(io_base+0x10u+slot*4u,length);
 for(u32 spin=0;spin<1000000u;++spin){
  const u32 status=in32(io_base+0x10u+slot*4u);
  if(status&0x00008000u){++tx_packets;return true;}
  if(status&0x00004000u){++tx_errors;return false;}
  if(!(spin&0x3FFu))asm volatile("pause");
 }
 ++tx_errors;return false;
}
void rtl8139_poll(){
 if(!ready)return;
 ++poll_calls;
 u8 frame[MAX_FRAME];
 for(u32 packet=0;packet<32u;++packet){
  // CBR is the controller's write cursor. Compare it to our consumer cursor.
  const u32 hw_write=(u32)(in16((u16)(io_base+0x3Au))&(RX_RING_SIZE-1u));
  last_hw_write=hw_write;
  if(hw_write==rx_offset){++poll_empty;break;}
  u16 status=read_ring16(rx_offset);
  u16 size=read_ring16(rx_offset+2u);
  last_rx_status=status;last_rx_size=size;
  if(size<4u||size>MAX_FRAME+4u){
   ++rx_errors;
   rx_offset=hw_write;
   out16(io_base+0x38u,(u16)(rx_offset-16u));
   break;
  }
  const u32 frame_length=(u32)size-4u;
  if((status&1u)&&frame_length>=14u){
   ++rx_packets;
   copy_ring(rx_offset+4u,frame,frame_length);
   network_receive_frame(frame,frame_length);
  }else ++rx_errors;
  rx_offset=(rx_offset+4u+(u32)size+3u)&~3u;
  rx_offset&=RX_RING_SIZE-1u;
  out16(io_base+0x38u,(u16)(rx_offset-16u));
 }
}
