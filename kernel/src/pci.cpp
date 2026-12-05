#include "pci.hpp"
namespace {
const u16 PCI_ADDRESS=0x0CF8u,PCI_DATA=0x0CFCu;
const u32 MAX_PCI_DEVICES=128u;
PciDevice devices[MAX_PCI_DEVICES];u32 device_count=0;
inline void out32(u16 port,u32 value){asm volatile("outl %0,%1"::"a"(value),"Nd"(port):"memory");}
inline u32 in32(u16 port){u32 value;asm volatile("inl %1,%0":"=a"(value):"Nd"(port):"memory");return value;}
u32 read_config(u8 bus,u8 slot,u8 function,u8 offset){
 out32(PCI_ADDRESS,0x80000000u|((u32)bus<<16)|((u32)slot<<11)|((u32)function<<8)|((u32)offset&0xFCu));
 return in32(PCI_DATA);
}
void write_config16(u8 bus,u8 slot,u8 function,u8 offset,u16 value){
 out32(PCI_ADDRESS,0x80000000u|((u32)bus<<16)|((u32)slot<<11)|((u32)function<<8)|((u32)offset&0xFCu));
 asm volatile("outw %0,%1"::"a"(value),"Nd"((u16)(PCI_DATA+(offset&2u))):"memory");
}
}
void pci_init(){
 device_count=0;
 for(u32 bus=0;bus<256u;++bus)for(u32 slot=0;slot<32u;++slot){
  const u32 id0=read_config((u8)bus,(u8)slot,0,0);
  if((id0&0xFFFFu)==0xFFFFu)continue;
  const u8 header=(u8)(read_config((u8)bus,(u8)slot,0,0x0Cu)>>16);
  const u32 functions=(header&0x80u)?8u:1u;
  for(u32 function=0;function<functions;++function){
   const u32 id=function?read_config((u8)bus,(u8)slot,(u8)function,0):id0;
   const u16 vendor=(u16)id,device=(u16)(id>>16);
   if(vendor==0xFFFFu)continue;
   const u32 classreg=read_config((u8)bus,(u8)slot,(u8)function,8);
   const u32 hdr=read_config((u8)bus,(u8)slot,(u8)function,0x0C);
   const u32 bar0=read_config((u8)bus,(u8)slot,(u8)function,0x10);
   if(device_count>=MAX_PCI_DEVICES)continue;
   PciDevice& d=devices[device_count++];
   d.bus=(u8)bus;d.slot=(u8)slot;d.function=(u8)function;
   d.vendor_id=vendor;d.device_id=device;d.revision=(u8)classreg;
   d.programming_interface=(u8)(classreg>>8);d.subclass=(u8)(classreg>>16);d.class_code=(u8)(classreg>>24);
   d.header_type=(u8)(hdr>>16);d.bar0=bar0;
  }
 }
}
u32 pci_device_count(){return device_count;}
bool pci_find_device(u16 vendor,u16 device,PciDevice* result){
 for(u32 i=0;i<device_count;++i)if(devices[i].vendor_id==vendor&&devices[i].device_id==device){
  if(result)*result=devices[i];return true;
 }
 return false;
}
u32 pci_config_read32(const PciDevice* d,u8 offset){
 if(!d)return 0xFFFFFFFFu;
 return read_config(d->bus,d->slot,d->function,offset);
}
void pci_config_write16(const PciDevice* d,u8 offset,u16 value){
 if(d)write_config16(d->bus,d->slot,d->function,offset,value);
}
