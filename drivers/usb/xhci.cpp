#include "pci.hpp"
#include "driver.hpp"
#include "console.hpp"
#include "types.hpp"

namespace {
const u32 XHCI_MMIO_WINDOW=0x10000u;
PciDevice controller={};
bool controller_found=false;

inline u32 mmio_read(u32 base,u32 offset){
 return *(volatile u32*)(base+offset);
}
void write_number(u32 value){
 char digits[10];u32 count=0;
 if(!value){console_put_char('0');return;}
 while(value&&count<sizeof(digits)){digits[count++]=(char)('0'+value%10u);value/=10u;}
 while(count)console_put_char(digits[--count]);
}
void write_hex(u32 value){
 static const char digits[]="0123456789ABCDEF";
 for(i32 shift=28;shift>=0;shift-=4)console_put_char(digits[(value>>(u32)shift)&15u]);
}
bool map_controller(u32* mapped,u32* physical){
 if(!mapped||!physical||!controller_found)return false;
 const u32 bar=controller.bars[0];
 if(!bar||(bar&1u))return false;
 const u32 type=(bar>>1)&3u;
 if(type==1u||type==3u||(type==2u&&controller.bars[1]!=0u))return false;
 const u32 address=bar&0xFFFFFFF0u;
 if(!address||(address&0xFFFu)||address>0xFFFF0000u)return false;
 if(!driver_resource_map_mmio(address,XHCI_MMIO_WINDOW,mapped))return false;
 *physical=address;
 return true;
}
}

bool usb_xhci_probe(){
 controller_found=false;
 for(u32 i=0;i<pci_device_count();++i){
  PciDevice candidate={};
  if(!pci_device_at(i,&candidate))continue;
  if(candidate.class_code==0x0Cu&&candidate.subclass==0x03u&&
     candidate.programming_interface==0x30u){
   controller=candidate;controller_found=true;return true;
  }
 }
 return false;
}

/*
 * This is deliberately a read-only capability probe, not a USB 3 transfer
 * driver yet. It leaves firmware ownership and controller state untouched;
 * the command/event rings and device contexts will be added with enumeration.
 */
bool usb_xhci_start(){
 if(!controller_found)return false;
 u32 mapped=0,physical=0;
 if(!map_controller(&mapped,&physical)){
  console_write_line("USB xHCI: PCI controller found, but its MMIO BAR could not be mapped safely.");
  return false;
 }
 const u16 pci_command=(u16)pci_config_read32(&controller,0x04u);
 const bool restore_memory_enable=(pci_command&0x0002u)==0u;
 if(restore_memory_enable)
  pci_config_write16(&controller,0x04u,(u16)(pci_command|0x0002u));
 const u32 cap_length=*(volatile u8*)mapped;
 const u32 version=(*(volatile u16*)(mapped+2u));
 const u32 hcs1=mmio_read(mapped,0x04u);
 const u32 hcc1=mmio_read(mapped,0x10u);
 const u32 doorbell=mmio_read(mapped,0x14u)&~3u;
 const u32 runtime=mmio_read(mapped,0x18u)&~0x1Fu;
 const u32 max_slots=hcs1&0xFFu;
 const u32 max_intrs=(hcs1>>8)&0x7FFu;
 const u32 max_ports=(hcs1>>24)&0xFFu;
 bool valid=cap_length>=0x20u&&cap_length<0x80u&&
            version>=0x0096u&&max_slots&&max_intrs&&max_ports&&
            doorbell<XHCI_MMIO_WINDOW&&runtime<XHCI_MMIO_WINDOW&&
            cap_length+0x400u+max_ports*0x10u<=XHCI_MMIO_WINDOW;
 if(!valid){
  console_write("USB xHCI: invalid capability registers; BAR=0x");write_hex(physical);
  console_write(" CAPLENGTH=0x");write_hex(cap_length);
  console_write(" HCIVERSION=0x");write_hex(version);
  console_write(" HCSPARAMS1=0x");write_hex(hcs1);
  console_write(" HCCPARAMS1=0x");write_hex(hcc1);
  console_write(" DBOFF=0x");write_hex(mmio_read(mapped,0x14u));
  console_write(" RTSOFF=0x");write_hex(mmio_read(mapped,0x18u));
  console_write_line("");
  console_write("USB xHCI: decoded slots=");write_number(max_slots);
  console_write(" interrupters=");write_number(max_intrs);
  console_write(" ports=");write_number(max_ports);
  console_write(" doorbell=");write_number(doorbell);
  console_write(" runtime=");write_number(runtime);
  console_write_line("");
  (void)driver_resource_unmap_mmio(mapped,XHCI_MMIO_WINDOW);
  if(restore_memory_enable)pci_config_write16(&controller,0x04u,pci_command);
  return false;
 }

 console_write("USB xHCI: capability probe OK; PCI ");
 write_hex(((u32)controller.bus<<8)|((u32)controller.slot<<3)|controller.function);
 console_write(", version ");
 write_number((version>>8)&0xFFu);console_put_char('.');
 write_number(version&0xFFu);
 console_write(", slots=");write_number(max_slots);
 console_write(", ports=");write_number(max_ports);
 console_write(", interrupters=");write_number(max_intrs);
 console_write_line(".");

 const u32 extended=(hcc1>>16)&0xFFFFu;
 u32 offset=extended*4u;
 bool protocol_seen=false;
 for(u32 guard=0;offset&&guard<64u&&offset+16u<=XHCI_MMIO_WINDOW;++guard){
  const u32 header=mmio_read(mapped,offset);
  const u32 id=header&0xFFu;
  const u32 next=(header>>8)&0xFFu;
  if(id==1u){
   const u32 legacy=mmio_read(mapped,offset+4u);
   console_write("USB xHCI: legacy BIOS handoff capability present; BIOS-owned=");
   console_write_line((legacy&(1u<<16))?"yes":"no");
  }else if(id==2u){
   const u32 name=mmio_read(mapped,offset+4u);
   if(name==0x20425355u){
    const u32 ports=mmio_read(mapped,offset+8u);
    const u32 major=(header>>24)&0xFFu;
    const u32 minor=(header>>16)&0xFFu;
    console_write("USB xHCI: Supported Protocol USB ");
    write_number(major);console_put_char('.');
    write_number(minor);
    console_write(", ports ");write_number(ports&0xFFu);
    const u32 port_count=(ports>>8)&0xFFu;
    if(port_count){
     console_write("..");write_number((ports&0xFFu)+port_count-1u);
     console_write_line(".");
    }else{
     console_write_line(" (no ports reported).");
    }
    if(major>=3u&&((ports>>8)&0xFFu)!=0u)protocol_seen=true;
   }
  }
  if(!next)break;
  const u32 next_offset=offset+next*4u;
  if(next_offset<=offset)break;
  offset=next_offset;
 }
 if(!protocol_seen)
  console_write_line("USB xHCI: no USB 3.x Supported Protocol capability was reported.");
 console_write_line("USB xHCI: device enumeration and USB 3 mass-storage transfers are not enabled in this stage.");
 const bool released=driver_resource_unmap_mmio(mapped,XHCI_MMIO_WINDOW);
 if(restore_memory_enable)pci_config_write16(&controller,0x04u,pci_command);
 if(!released){
  console_write_line("USB xHCI: MMIO lease could not be released.");
  return false;
 }
 (void)physical;
 return true;
}

bool usb_xhci_stop(){
 return true;
}
