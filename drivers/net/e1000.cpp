#include "e1000.hpp"
#include "pci.hpp"
#include "memory.hpp"
#include "console.hpp"
#include "paging.hpp"
#include "driver.hpp"
extern void network_receive_frame(const u8* frame,u32 length);
namespace {
const u32 RX_COUNT=32u,TX_COUNT=8u,MAX_FRAME=1536u;
const u32 CTRL=0x0000u,STATUS=0x0008u,IMC=0x00D8u;
const u32 RCTL=0x0100u,TCTL=0x0400u,TIPG=0x0410u;
const u32 RDBAL=0x2800u,RDBAH=0x2804u,RDLEN=0x2808u,RDH=0x2810u,RDT=0x2818u;
const u32 TDBAL=0x3800u,TDBAH=0x3804u,TDLEN=0x3808u,TDH=0x3810u,TDT=0x3818u;
const u32 RAL=0x5400u,RAH=0x5404u;
struct __attribute__((packed,aligned(16))) RxDescriptor {u32 address_low,address_high;u16 length,checksum;u8 status,errors;u16 special;};
struct __attribute__((packed,aligned(16))) TxDescriptor {u32 address_low,address_high;u16 length;u8 checksum_offset,command,status,checksum_start;u16 special;};
u32 mmio_base=0;
u32 rx_ring=0,tx_ring=0,rx_buffers=0,tx_buffers=0,rx_index=0,tx_index=0;
u8 mac_address[6];bool ready=false;
PciDevice pci_device={};bool pci_device_valid=false;
u32 rx_packets=0,rx_errors=0,tx_packets=0,tx_errors=0;
u32 reg_read(u32 reg){return *(volatile u32*)(mmio_base+reg);}
void reg_write(u32 reg,u32 value){*(volatile u32*)(mmio_base+reg)=value;}
void print_number(u32 value){
 char digits[11];u32 count=0;if(!value){console_put_char('0');return;}
 while(value&&count<10u){digits[count++]=(char)('0'+value%10u);value/=10u;}
 while(count)console_put_char(digits[--count]);
}
volatile RxDescriptor* rx_desc(){return (volatile RxDescriptor*)rx_ring;}
volatile TxDescriptor* tx_desc(){return (volatile TxDescriptor*)tx_ring;}
bool release_dma(){
 bool released=true;
 if(rx_ring){if(driver_resource_free_pages(rx_ring,1u))rx_ring=0;else released=false;}
 if(tx_ring){if(driver_resource_free_pages(tx_ring,1u))tx_ring=0;else released=false;}
 if(rx_buffers){if(driver_resource_free_pages(rx_buffers,RX_COUNT))rx_buffers=0;else released=false;}
 if(tx_buffers){if(driver_resource_free_pages(tx_buffers,TX_COUNT))tx_buffers=0;else released=false;}
 return released;
}
bool release_mmio(){
 if(!mmio_base)return true;
 if(!driver_resource_unmap_mmio(mmio_base,0x20000u))return false;
 mmio_base=0;return true;
}
bool allocate_dma(){
 rx_ring=driver_resource_alloc_pages(1);tx_ring=driver_resource_alloc_pages(1);
 rx_buffers=driver_resource_alloc_pages(RX_COUNT);tx_buffers=driver_resource_alloc_pages(TX_COUNT);
 if(!rx_ring||!tx_ring||!rx_buffers||!tx_buffers)return false;
 for(u32 i=0;i<4096u;++i){((u8*)rx_ring)[i]=0;((u8*)tx_ring)[i]=0;}
 for(u32 i=0;i<RX_COUNT*4096u;++i)((u8*)rx_buffers)[i]=0;
 for(u32 i=0;i<TX_COUNT*4096u;++i)((u8*)tx_buffers)[i]=0;
 return true;
}
bool reset_device(){
 reg_write(CTRL,reg_read(CTRL)|(1u<<26));
 for(u32 i=0;i<1000000u;++i){if(!(reg_read(CTRL)&(1u<<26)))return true;asm volatile("pause");}
 return false;
}
}
bool e1000_init(){
 if(mmio_base||rx_ring||tx_ring||rx_buffers||tx_buffers)return false;
 ready=false;pci_device_valid=false;rx_index=tx_index=0;rx_packets=rx_errors=tx_packets=tx_errors=0;
 PciDevice device;bool found=false;
 const u16 ids[][2]={{0x8086u,0x100Eu},{0x8086u,0x100Fu},{0x8086u,0x1010u}};
 for(u32 i=0;i<sizeof(ids)/sizeof(ids[0]);++i)if(pci_find_device(ids[i][0],ids[i][1],&device)){found=true;break;}
 if(!found)return false;
 pci_device=device;pci_device_valid=true;
 // 82540EM uses memory-mapped registers through PCI BAR0.
 if(device.bars[0]&1u)return false;
 const u32 bar_type=(device.bars[0]>>1)&3u;
 if(bar_type==2u)return false; // 64-bit BARs are not implemented by this 32-bit driver.
 const u32 physical_base=device.bars[0]&~0x0Fu;
 if(!physical_base||!driver_resource_map_mmio(physical_base,0x20000u,&mmio_base))return false;
 const u16 command=(u16)pci_config_read32(&device,0x04u);
 pci_config_write16(&device,0x04u,(u16)(command|0x0006u));
 if(!reset_device()){console_write_line("Intel e1000: reset timed out.");return false;}
 if(!allocate_dma()){console_write_line("Intel e1000: DMA allocation failed.");return false;}
 const u32 low=reg_read(RAL),high=reg_read(RAH);
 mac_address[0]=(u8)low;mac_address[1]=(u8)(low>>8);mac_address[2]=(u8)(low>>16);mac_address[3]=(u8)(low>>24);
 mac_address[4]=(u8)high;mac_address[5]=(u8)(high>>8);
 bool valid=false;for(u32 i=0;i<6u;++i)if(mac_address[i])valid=true;
 if(!valid){
  console_write("Intel e1000: BAR0=");print_number(physical_base);
  console_write(" MMIO=");print_number(mmio_base);
  console_write(" CTRL=");print_number(reg_read(CTRL));
  console_write(" STATUS=");print_number(reg_read(STATUS));
  console_write(" RAL=");print_number(low);
  console_write(" RAH=");print_number(high);console_write_line("");
  console_write_line("Intel e1000: MAC registers returned zero.");return false;
 }
 for(u32 i=0;i<RX_COUNT;++i){volatile RxDescriptor& d=rx_desc()[i];d.address_low=rx_buffers+i*4096u;d.address_high=0;d.length=d.checksum=d.special=0;d.status=d.errors=0;}
 for(u32 i=0;i<TX_COUNT;++i){volatile TxDescriptor& d=tx_desc()[i];d.address_low=tx_buffers+i*4096u;d.address_high=0;d.length=0;d.checksum_offset=d.command=d.checksum_start=0;d.status=1;d.special=0;}
 reg_write(IMC,0xFFFFFFFFu);reg_write(RCTL,0u);reg_write(TCTL,0u);
 reg_write(RDBAL,rx_ring);reg_write(RDBAH,0u);reg_write(RDLEN,RX_COUNT*16u);reg_write(RDH,0u);reg_write(RDT,RX_COUNT-1u);
 reg_write(TDBAL,tx_ring);reg_write(TDBAH,0u);reg_write(TDLEN,TX_COUNT*16u);reg_write(TDH,0u);reg_write(TDT,0u);
 reg_write(TIPG,0x0060200Au);reg_write(TCTL,0x0004010Au);
 // Enable receive, accept broadcast frames and strip the Ethernet FCS.
 reg_write(RCTL,0x04008002u);
 ready=true;console_write_line("Intel PRO/1000 e1000: 82540EM-compatible adapter ready (polling mode).");return true;
}
bool e1000_shutdown(){
 if(!mmio_base){ready=false;rx_ring=tx_ring=rx_buffers=tx_buffers=0;return true;}
 // Stop both DMA engines and mask device interrupts before resetting.
 ready=false;
 reg_write(RCTL,0u);reg_write(TCTL,0u);reg_write(IMC,0xFFFFFFFFu);
 if(!reset_device())return false;
 // Reset completion guarantees the controller no longer accesses DMA buffers.
 rx_ring=tx_ring=rx_buffers=tx_buffers=0;
 mmio_base=0;rx_index=tx_index=0;
 return true;
}
bool e1000_shutdown(){
 ready=false;
 if(mmio_base){
  reg_write(IMC,0xFFFFFFFFu);
  reg_write(RCTL,reg_read(RCTL)&~0x00000002u);
  reg_write(TCTL,reg_read(TCTL)&~0x00000002u);
  (void)reg_read(STATUS);
  bool engines_disabled=false;
  for(u32 spin=0;spin<1000000u;++spin){
   if(!(reg_read(RCTL)&0x00000002u)&&!(reg_read(TCTL)&0x00000002u)){engines_disabled=true;break;}
   if(!(spin&0x3FFu))asm volatile("pause");
  }
  if(!engines_disabled||!reset_device())return false;
 }
 if(pci_device_valid){
  const u16 command=(u16)pci_config_read32(&pci_device,0x04u);
  pci_config_write16(&pci_device,0x04u,(u16)(command&~0x0004u));
 }
 if(!release_dma())return false;
 if(!release_mmio())return false;
 if(pci_device_valid){
  const u16 command=(u16)pci_config_read32(&pci_device,0x04u);
  pci_config_write16(&pci_device,0x04u,(u16)(command&~0x0002u));
 }
 pci_device_valid=false;return true;
}
bool e1000_ready(){return ready;}
const u8* e1000_mac(){return ready?mac_address:0;}
u32 e1000_rx_packets(){return rx_packets;}u32 e1000_rx_errors(){return rx_errors;}
u32 e1000_tx_packets(){return tx_packets;}u32 e1000_tx_errors(){return tx_errors;}
u32 e1000_status(){return ready?reg_read(STATUS):0;}
u32 e1000_rx_cursor(){return ready?reg_read(RDH):0;}
u32 e1000_rx_config(){return ready?reg_read(RCTL):0;}
bool e1000_send(const u8* frame,u32 length){
 if(!ready||!frame||length<14u||length>MAX_FRAME)return false;
 volatile TxDescriptor& d=tx_desc()[tx_index];
 for(u32 spin=0;spin<1000000u&&!(d.status&1u);++spin)asm volatile("pause");
 if(!(d.status&1u)){++tx_errors;return false;}
 u8* target=(u8*)(tx_buffers+tx_index*4096u);for(u32 i=0;i<length;++i)target[i]=frame[i];
 d.length=(u16)length;d.command=0x0Bu;d.status=0;
 tx_index=(tx_index+1u)%TX_COUNT;reg_write(TDT,tx_index);
 for(u32 spin=0;spin<1000000u;++spin){if(d.status&1u){++tx_packets;return true;}if(!(spin&0x3FFu))asm volatile("pause");}
 ++tx_errors;return false;
}
void e1000_poll(){
 if(!ready)return;u8 frame[MAX_FRAME];
 for(u32 count=0;count<RX_COUNT;++count){
  volatile RxDescriptor& d=rx_desc()[rx_index];if(!(d.status&1u))break;
  const u16 length=d.length;const u8 errors=d.errors;
  if(!errors&&length>=14u&&length<=MAX_FRAME){
   const u8* source=(const u8*)(rx_buffers+rx_index*4096u);
   for(u32 i=0;i<length;++i)frame[i]=source[i];
   ++rx_packets;network_receive_frame(frame,length);
  }else ++rx_errors;
  d.length=0;d.checksum=0;d.errors=0;d.status=0;d.special=0;
  reg_write(RDT,rx_index);rx_index=(rx_index+1u)%RX_COUNT;
 }
}
