#include "block.hpp"
#include "types.hpp"
#include "console.hpp"
#include "pci.hpp"
#include "usb_hid.hpp"
#include "service.hpp"
void console_write_number(u32 value);
void console_write_hex(u32 value);
namespace {
const u32 MAX_TDS=128u,USB_TIMEOUT=60000000u,MAX_HID_ENDPOINTS=8u,MAX_HUBS=8u;
const u32 CBW_SIG=0x43425355u,CSW_SIG=0x53425355u;
struct __attribute__((aligned(16))) TD{volatile u32 link,status;u32 token,buffer;};
struct __attribute__((aligned(16))) QH{volatile u32 horizontal,element;};
struct __attribute__((packed)) Setup{u8 type,request;u16 value,index,length;};
struct __attribute__((packed)) CBW{u32 signature,tag,transfer_length;u8 flags,lun,command_length,command[16];};
alignas(4096) u32 frames[1024];
alignas(16) TD tds[MAX_TDS];alignas(16) QH queue;
alignas(4096) u8 descriptor[512];
alignas(16) u8 capacity[8],csw_data[13];
alignas(4096) u8 sector_bounce[512];
alignas(4096) u8 multi_sector_bounce[8u * 512u];
u16 io_base=0,ep_in_size=0,ep_out_size=0;
PciDevice controller_device={};bool controller_device_valid=false,quiescing=false;
u8 address=0,ep_in=0,ep_out=0,toggle_in=0,toggle_out=0;
u32 sectors=0,tag_counter=1;bool hc_ready=false,device_ready=false;
bool low_speed=false,storage_low_speed=false;
u8 next_address=1,storage_address=0,storage_ep_in=0,storage_ep_out=0,storage_interface=0;
u8 storage_toggle_in=0,storage_toggle_out=0;
u16 storage_ep_in_size=0,storage_ep_out_size=0,storage_ep0_size=8;
alignas(16) u8 hub_descriptor[16],hub_port_status[4];
struct __attribute__((aligned(16))) UhciHidSlot {
 QH qh;TD td;u8 report[64];int hid_id;
 u8 address,endpoint,protocol,toggle;u16 packet;bool low_speed,active;
};
struct HubRecord {bool active,low_speed;u8 address,mps,ports;u16 connected_mask;};
UhciHidSlot hid_slots[MAX_HID_ENDPOINTS];u32 hid_count=0;
HubRecord hubs[MAX_HUBS];u32 hub_count=0;
u32 last_hotplug_tick=0;u8 root_connect_mask=0;bool hotplug_rescanning=false;
inline u8 in8(u16 p){u8 v;asm volatile("inb %1,%0":"=a"(v):"Nd"(p):"memory");return v;}
inline u16 in16(u16 p){u16 v;asm volatile("inw %1,%0":"=a"(v):"Nd"(p):"memory");return v;}
inline void out8(u16 p,u8 v){asm volatile("outb %0,%1"::"a"(v),"Nd"(p):"memory");}
inline void out16(u16 p,u16 v){asm volatile("outw %0,%1"::"a"(v),"Nd"(p):"memory");}
inline void out32(u16 p,u32 v){asm volatile("outl %0,%1"::"a"(v),"Nd"(p):"memory");}
void delay(u32 n){for(u32 i=0;i<n;++i)asm volatile("pause");}
bool wait_frames(u32 count){
 if(!hc_ready)return false;
 u16 previous=(u16)(in16(io_base+6u)&0x07FFu);
 u32 elapsed=0;
 const u32 limit=count*200000u+2000000u;
 for(u32 spin=0;spin<limit;++spin){
  u16 current=(u16)(in16(io_base+6u)&0x07FFu);
  elapsed+=(u32)((current-previous)&0x07FFu);
  previous=current;
  if(elapsed>=count)return true;
  if(!(spin&0x3FFu))asm volatile("pause");
 }
 return false;
}
bool find_controller(){
 io_base=0;controller_device_valid=false;
 for(u32 i=0;i<pci_device_count();++i){
  PciDevice device;if(!pci_device_at(i,&device))continue;
  if(device.class_code!=0x0Cu||device.subclass!=0x03u||device.programming_interface!=0x00u)continue;
  const u32 bar=device.bars[4];if(!(bar&1u))continue;
  io_base=(u16)(bar&0xFFFCu);if(!io_base)continue;
  const u16 command=(u16)pci_config_read32(&device,0x04u);
  pci_config_write16(&device,0x04u,(u16)(command|0x0005u));
  controller_device=device;controller_device_valid=true;
  return true;
 }
 return false;
}
bool start_controller(){
 out16(io_base,4u);delay(100000u);out16(io_base,0);delay(100000u);out16(io_base,2u);
 bool reset=false;for(u32 i=0;i<1000000u;++i)if(!(in16(io_base)&2u)){reset=true;break;}
 if(!reset)return false;
 out16(io_base+2u,0x3Fu);out16(io_base+4u,0);out8(io_base+0x0Cu,0x40u);
 for(u32 i=0;i<1024u;++i)frames[i]=((u32)&queue&0xFFFFFFF0u)|2u;
 queue.horizontal=1u;queue.element=1u;out32(io_base+8u,(u32)frames);out16(io_base+6u,0);out16(io_base,0x00C1u);
 for(u32 i=0;i<1000000u;++i){if(!(in16(io_base+2u)&0x20u)){hc_ready=true;return true;}}
 return false;
}
bool reset_port(u16 port){
 if(in8(port)==0xFFu)return false;
 // PORTSC CSC/PEC flags are write-one-to-clear. Do not echo the complete
 // status word: a concurrent reconnect can otherwise be acknowledged away.
 u16 v=in16(port);
 if(!(v&0x0001u)){console_write_line("USB: root port has no connected device.");return false;}
 out16(port,0x000Au); // clear stale connect/enable-change flags
 out16(port,0x0200u); // assert PORT_RESET without writing W1C bits
 if(!wait_frames(50u)){console_write_line("USB: UHCI frame timer stalled during port reset.");return false;}
 v=in16(port);
 if(!(v&0x0001u)){console_write_line("USB: device disconnected during reset.");return false;}
 out16(port,0x000Au); // deassert reset; keep PE disabled until reset settles
 if(!wait_frames(10u)){console_write_line("USB: UHCI frame timer stalled after port reset.");return false;}
 v=in16(port);
 if(!(v&0x0001u)){console_write_line("USB: device disconnected after reset.");return false;}
 low_speed=(v&(1u<<8))!=0;
 // Explicitly set PORT_ENABLE after the reset settle interval.
 out16(port,0x000Eu); // PE=1, CSC=1, PEC=1
 if(!wait_frames(1u)){console_write_line("USB: UHCI frame timer stalled while enabling port.");return false;}
 v=in16(port);
 if(!(v&0x0001u)){console_write_line("USB: device disconnected while enabling port.");return false;}
 if(!(v&0x0004u)){
  out16(port,0x000Eu);
  if(!wait_frames(1u)){console_write_line("USB: UHCI frame timer stalled during port-enable retry.");return false;}
  v=in16(port);
 }
 if(!(v&0x0004u)){
  console_write("USB: UHCI port did not enable after reset; PORTSC=");
  console_write_hex(v);console_write_line("");
  return false;
 }
 // Clear only the two W1C event flags; preserve PE through explicit write.
 out16(port,0x000Eu);
 return true;
}
u32 token_len(u32 n){return n?((n-1u)&0x7FFu):0x7FFu;}
u32 token(u8 pid,u8 addr,u8 ep,u8 toggle,u32 len){return pid|((u32)(addr&0x7Fu)<<8)|((u32)(ep&15u)<<15)|((u32)(toggle&1u)<<19)|(token_len(len)<<21);}
u32 actual_len(const TD& t){u32 n=t.status&0x7FFu;return n==0x7FFu?0u:n+1u;}
void prepare(u32 i,u8 pid,u8 addr,u8 ep,u8 tog,void* buf,u32 len,bool short_ok){
 tds[i].status=0x18800000u|(low_speed?(1u<<26):0u)|(short_ok?0x20000000u:0u);tds[i].token=token(pid,addr,ep,tog,len);tds[i].buffer=len?(u32)buf:0u;
}
bool submit(u32 count){
 if(!count||count>MAX_TDS||!hc_ready)return false;
 for(u32 i=0;i<count;++i)tds[i].link=i+1u<count?((u32)&tds[i+1u]&0xFFFFFFF0u):1u;
 tds[count-1u].status|=0x01000000u;queue.element=(u32)&tds[0]&0xFFFFFFF0u;
 bool done=false;
 for(u32 spin=0;spin<USB_TIMEOUT;++spin){done=true;for(u32 i=0;i<count;++i)if(tds[i].status&0x00800000u){done=false;break;}if(done)break;if(!(spin&0x3FFu))asm volatile("pause");}
 queue.element=1u;if(!done)return false;
 for(u32 i=0;i<count;++i)if(tds[i].status&0x007E0000u)return false;
 return true;
}
bool control(u8 addr,u8 mps,const Setup& s,void* data,u32 len,bool input){
 if(!mps||len>sizeof(descriptor))return false;u32 n=0;
 prepare(n++,0x2Du,addr,0,0,(void*)&s,8u,false);u8 tog=1;u32 off=0;
 while(off<len){u32 chunk=len-off<mps?len-off:mps;if(n>=MAX_TDS-1u)return false;prepare(n++,input?0x69u:0xE1u,addr,0,tog,(u8*)data+off,chunk,false);off+=chunk;tog^=1u;}
 prepare(n++,(!len||!input)?0x69u:0xE1u,addr,0,1,0,0,false);return submit(n);
}
bool request(u8 addr,u8 mps,u8 type,u8 req,u16 value,u16 index,void* data,u16 len,bool input){
 Setup s={type,req,value,index,len};return control(addr,mps,s,data,len,input);
}
bool bulk(u8 ep,u16 mps,void* data,u32 len,bool input){
 if(!mps||mps>512u||len>65536u)return false;
 u8 epnum=ep&15u,*buf=(u8*)data,tog=input?toggle_in:toggle_out;u32 off=0,n=0;
 if(!len)prepare(n++,input?0x69u:0xE1u,address,epnum,tog,0,0,input);
 while(off<len&&n<MAX_TDS){u32 chunk=len-off<mps?len-off:mps;prepare(n++,input?0x69u:0xE1u,address,epnum,tog,buf+off,chunk,false);off+=chunk;tog^=1u;}
 if(off!=len||!submit(n))return false;
 u32 done=0;
 for(u32 i=0;i<n;++i){u32 actual=actual_len(tds[i]);u32 e=(tds[i].token>>21)&0x7FFu;u32 expected=e==0x7FFu?0u:e+1u;if(actual!=expected)return false;done+=actual;}
 if(input)toggle_in=tog;else toggle_out=tog;
 return !len||done==len;
}
bool command_once(const u8* c,u8 clen,void* data,u32 size,bool input){
 const bool write_command=clen&&c[0]==0x2Au;
 CBW cbw;cbw.signature=CBW_SIG;cbw.tag=tag_counter++;cbw.transfer_length=size;cbw.flags=input?0x80u:0u;cbw.lun=0;cbw.command_length=clen;
 for(u32 i=0;i<16u;++i)cbw.command[i]=i<clen?c[i]:0;
 if(!bulk(ep_out,ep_out_size,&cbw,sizeof(cbw),false)){
  console_write_line("UHCI BOT: CBW bulk-OUT transfer failed.");
  if(write_command)console_write_line("UHCI BOT WRITE: command block transfer failed.");
  return false;
 }
 if(size&&!bulk(input?ep_in:ep_out,input?ep_in_size:ep_out_size,data,size,input)){
  console_write_line(input?"UHCI BOT: data bulk-IN transfer failed.":"UHCI BOT: data bulk-OUT transfer failed.");
  if(write_command)console_write_line("UHCI BOT WRITE: data stage failed.");
  return false;
 }
 for(u32 i=0;i<13u;++i)csw_data[i]=0;
 const u8 status_toggle=toggle_in;
 bool status_ok=bulk(ep_in,ep_in_size,csw_data,13u,true);
 if(!status_ok){
  // A lost/duplicated DATA packet can leave a BOT status transfer out of
  // sync even though the CBW and data stage completed. Retry the CSW once
  // with the alternate DATA PID; only commit the toggle selected by a
  // successfully completed transfer.
  toggle_in=(u8)(status_toggle^1u);
  for(u32 i=0;i<13u;++i)csw_data[i]=0;
  status_ok=bulk(ep_in,ep_in_size,csw_data,13u,true);
  if(status_ok&&write_command)
   console_write_line("UHCI BOT WRITE: recovered CSW DATA toggle synchronization.");
 }
 if(!status_ok){
  toggle_in=status_toggle;
  console_write_line("UHCI BOT: CSW bulk-IN transfer failed after DATA toggle retry.");
  if(write_command){
   console_write_line("UHCI BOT WRITE: status stage failed after toggle resync.");
   console_write("  TD status=");console_write_hex(tds[0].status);
   console_write(" token=");console_write_hex(tds[0].token);
   console_write(" IN endpoint=");console_write_number(ep_in&15u);
   console_write(" toggle=");console_write_number(toggle_in);
   console_write(" max-packet=");console_write_number(ep_in_size);
   console_write_line("");
  }
  return false;
 }
 u32 sig=(u32)csw_data[0]|((u32)csw_data[1]<<8)|((u32)csw_data[2]<<16)|((u32)csw_data[3]<<24);
 u32 tag=(u32)csw_data[4]|((u32)csw_data[5]<<8)|((u32)csw_data[6]<<16)|((u32)csw_data[7]<<24);
 u32 residue=(u32)csw_data[8]|((u32)csw_data[9]<<8)|((u32)csw_data[10]<<16)|((u32)csw_data[11]<<24);
 const bool ok=sig==CSW_SIG&&tag==cbw.tag&&csw_data[12]==0&&residue==0;
 if(!ok){
  console_write("UHCI BOT: invalid CSW signature=");console_write_hex(sig);
  console_write(" tag=");console_write_hex(tag);
  console_write(" expected-tag=");console_write_hex(cbw.tag);
  console_write(" residue=");console_write_number(residue);
  console_write(" status=");console_write_number(csw_data[12]);
  console_write_line("");
  if(write_command)console_write_line("UHCI BOT WRITE: command status or residue rejected.");
 }
 return ok;
}
bool bot_reset_recovery(){
 if(!device_ready||!storage_ep0_size)return false;
 address=storage_address;low_speed=storage_low_speed;
 ep_in=storage_ep_in;ep_out=storage_ep_out;
 ep_in_size=storage_ep_in_size;ep_out_size=storage_ep_out_size;
 Setup reset={0x21u,0xFFu,0u,(u16)storage_interface,0u};
 if(!control(address,storage_ep0_size,reset,0,0,false)){
  console_write_line("UHCI BOT recovery: mass-storage reset request failed.");
  return false;
 }
 Setup clear_in={0x02u,0x01u,0u,(u16)storage_ep_in,0u};
 if(!control(address,storage_ep0_size,clear_in,0,0,false)){
  console_write_line("UHCI BOT recovery: clearing bulk-IN halt failed.");
  return false;
 }
 Setup clear_out={0x02u,0x01u,0u,(u16)storage_ep_out,0u};
 if(!control(address,storage_ep0_size,clear_out,0,0,false)){
  console_write_line("UHCI BOT recovery: clearing bulk-OUT halt failed.");
  return false;
 }
 toggle_in=toggle_out=0u;
 storage_toggle_in=storage_toggle_out=0u;
 console_write_line("UHCI BOT recovery: endpoints reset to DATA0.");
 return true;
}
bool command(const u8* c,u8 clen,void* data,u32 size,bool input){
 if(command_once(c,clen,data,size,input))return true;
 if(!device_ready||!bot_reset_recovery())return false;
 console_write_line("UHCI BOT recovery: retrying SCSI command.");
 return command_once(c,clen,data,size,input);
}
bool capacity_read(){
 u8 c[10]={0x25u,0,0,0,0,0,0,0,0,0};
 for(u32 i=0;i<8u;++i)capacity[i]=0;
 if(!command_once(c,10,capacity,8u,true)){
  // A newly attached USB mass-storage device can report SCSI UNIT ATTENTION
  // (for example, medium changed) on the first command after enumeration.
  // Consume the sense data before retrying READ CAPACITY; a BOT reset alone
  // does not clear the device's SCSI contingent-allegiance condition.
  alignas(16) u8 sense[18]={};
  const u8 sense_command[6]={0x03u,0u,0u,0u,18u,0u};
  console_write_line("USB: READ CAPACITY returned CHECK CONDITION; requesting SCSI sense.");
  if(!command_once(sense_command,6u,sense,18u,true)){
   console_write_line("USB: REQUEST SENSE failed after READ CAPACITY CHECK CONDITION.");
   return false;
  }
  u8 sense_key=0,asc=0,ascq=0;
  if((sense[0]&0x7Fu)==0x72u){
   sense_key=(u8)(sense[1]&0x0Fu);asc=sense[2];ascq=sense[3];
  }else{
   sense_key=(u8)(sense[2]&0x0Fu);asc=sense[12];ascq=sense[13];
  }
  console_write("USB: SCSI sense key=");console_write_number(sense_key);
  console_write(" ASC=");console_write_hex(asc);
  console_write(" ASCQ=");console_write_hex(ascq);console_write_line("");
  for(u32 i=0;i<8u;++i)capacity[i]=0;
  if(!command_once(c,10u,capacity,8u,true)){
   console_write_line("USB: READ CAPACITY retry failed after REQUEST SENSE.");
   return false;
  }
  console_write_line("USB: READ CAPACITY recovered after REQUEST SENSE.");
 }
 u32 last=((u32)capacity[0]<<24)|((u32)capacity[1]<<16)|((u32)capacity[2]<<8)|capacity[3];
 u32 size=((u32)capacity[4]<<24)|((u32)capacity[5]<<16)|((u32)capacity[6]<<8)|capacity[7];
 if(size!=512u||last==0xFFFFFFFFu){
  console_write("USB: READ CAPACITY returned last LBA=");console_write_number(last);
  console_write(" block-size=");console_write_number(size);console_write_line("");
  return false;
 }
 sectors=last+1u;
 return sectors!=0;
}
bool add_hid_schedule(u8 addr,u8 iface,u8 protocol,u8 endpoint,u16 packet,u8 interval) {
 if(hid_count>=MAX_HID_ENDPOINTS)return false;
 const int hid_id=usb_hid_register(USB_HID_UHCI,addr,iface,protocol,endpoint,packet,interval);
 if(hid_id<0)return false;
 UhciHidSlot& slot=hid_slots[hid_count];
 slot={};slot.hid_id=hid_id;slot.address=addr;slot.endpoint=endpoint;
 slot.protocol=protocol;slot.packet=packet;slot.low_speed=low_speed;
 slot.active=true;slot.toggle=0;
 slot.td.link=1u;
 slot.td.status=0x18800000u|(slot.low_speed?(1u<<26):0u)|(1u<<24);
 slot.td.token=token(0x69u,addr,(u8)(endpoint&15u),slot.toggle,packet);
 slot.td.buffer=(u32)slot.report;
 slot.qh.element=(u32)&slot.td&0xFFFFFFF0u;
 slot.qh.horizontal=1u;
 if(!hid_count)queue.horizontal=(u32)&slot.qh|2u;
 else hid_slots[hid_count-1u].qh.horizontal=(u32)&slot.qh|2u;
 ++hid_count;
 console_write_line(protocol==1u?"USB HID: boot keyboard scheduled on UHCI.":"USB HID: boot mouse scheduled on UHCI.");
 return true;
}
bool config_storage(u8 addr,u8 mps,const u8* cfg,u32 len){
 u8 config=0,iface=0xFFu,iface_number=0,iface_class=0,subclass=0,protocol=0,storage_iface=0;
 bool found_in=false,found_out=false;u8 storage_in=0,storage_out=0;u16 storage_in_size=0,storage_out_size=0;
 u8 hid_endpoint=0,hid_protocol=0,hid_interval=1;u16 hid_packet=0;u8 hid_iface=0;
 for(u32 off=0;off+2u<=len;){
  u8 n=cfg[off],type=cfg[off+1u];if(n<2u||off+n>len)return false;
  if(type==2u&&n>=9u)config=cfg[off+5u];
  else if(type==4u&&n>=9u){
   iface_number=cfg[off+2u];iface_class=cfg[off+5u];subclass=cfg[off+6u];protocol=cfg[off+7u];
   iface=(iface_class==8u&&subclass==6u&&protocol==0x50u)?iface_number:0xFFu;
   if(iface!=0xFFu)storage_iface=iface_number;
   found_in=false;found_out=false;
  } else if(type==5u&&n>=7u){
   const u8 ep=cfg[off+2u],attributes=cfg[off+3u]&3u;
   const u16 packet=(u16)cfg[off+4u]|((u16)cfg[off+5u]<<8);
   if(iface!=0xFFu&&attributes==2u&&packet&&packet<=512u){
    if(ep&0x80u){storage_in=ep;storage_in_size=packet;found_in=true;}
    else{storage_out=ep;storage_out_size=packet;found_out=true;}
   }
   if(iface_class==3u&&subclass==1u&&(protocol==1u||protocol==2u)&&
      attributes==3u&&(ep&0x80u)&&packet&&packet<=64u){
    hid_endpoint=ep;hid_packet=packet;hid_protocol=protocol;hid_interval=cfg[off+6u];hid_iface=iface_number;
   }
  }
  off+=n;
 }
 if(!config)return false;
 if(!request(addr,mps,0,9u,config,0,0,0,false)){console_write_line("USB: SET_CONFIGURATION failed.");return false;}
 bool any=false;
 if(hid_endpoint){
  if(request(addr,mps,0x21u,0x0Bu,0u,hid_iface,0,0u,false)){
   // SET_IDLE is optional for a polled boot mouse/keyboard; some devices
   // STALL it even though SET_PROTOCOL and interrupt reports work.
   (void)request(addr,mps,0x21u,0x0Au,0u,hid_iface,0,0u,false);
   if(add_hid_schedule(addr,hid_iface,hid_protocol,hid_endpoint,hid_packet,hid_interval))any=true;
   else console_write_line("USB HID: no free UHCI interrupt endpoint slot.");
  } else console_write_line("USB HID: boot protocol setup failed.");
 }
 if(found_in&&found_out){
  address=addr;toggle_in=0;toggle_out=0;ep_in=storage_in;ep_out=storage_out;
  ep_in_size=storage_in_size;ep_out_size=storage_out_size;
  storage_interface=storage_iface;storage_ep0_size=mps;
  // Reset the USB Mass Storage Bulk-Only Transport after every enumeration.
  // Hot-unplug can leave endpoint DATA toggles out of phase even when a new
  // device is assigned successfully; BOT reset + CLEAR_FEATURE(HALT) restores
  // the transport before the first SCSI command (READ CAPACITY).
  const bool bot_reset=request(addr,mps,0x21u,0xFFu,0u,storage_iface,0,0u,false);
  const bool clear_in=request(addr,mps,0x02u,1u,0u,storage_in,0,0u,false);
  const bool clear_out=request(addr,mps,0x02u,1u,0u,storage_out,0,0u,false);
  toggle_in=0;toggle_out=0;
  if(!bot_reset||!clear_in||!clear_out){
   console_write_line("USB: BOT reset or endpoint halt recovery failed.");
   return any;
  }
  if(capacity_read()){
   storage_address=address;storage_low_speed=low_speed;
   storage_ep_in=ep_in;storage_ep_out=ep_out;
   storage_ep_in_size=ep_in_size;storage_ep_out_size=ep_out_size;
   storage_toggle_in=toggle_in;storage_toggle_out=toggle_out;
   device_ready=true;any=true;
   console_write_line("USB: BOT mass-storage device enumerated.");
  } else console_write_line("USB: SCSI READ CAPACITY failed.");
 }
 return any;
}
bool enumerate_current(u32 depth);
bool scan_hub(u8 hub_addr,u8 hub_mps,bool hub_low_speed,u32 depth) {
 if(depth>=4u)return false;
 low_speed=hub_low_speed;
 for(u32 i=0;i<7u;++i)hub_descriptor[i]=0;
 if(!request(hub_addr,hub_mps,0xA0u,6u,0x2900u,0u,hub_descriptor,7u,true)) {
  console_write_line("USB: hub descriptor request failed.");return false;
 }
 const u8 ports=hub_descriptor[2];
 if(!ports||ports>8u||hub_count>=MAX_HUBS)return false;
 const u16 characteristics=(u16)hub_descriptor[3]|((u16)hub_descriptor[4]<<8);
 HubRecord& record=hubs[hub_count++];record={};record.active=true;record.address=hub_addr;
 record.mps=hub_mps;record.low_speed=hub_low_speed;record.ports=ports;
 console_write("USB: hub detected, ports=");
 console_write((ports<10u)?(ports==1u?"1":ports==2u?"2":ports==3u?"3":ports==4u?"4":ports==5u?"5":ports==6u?"6":ports==7u?"7":"8"):"8");
 console_write_line("");
 if((characteristics&3u)!=2u) {
  for(u32 port=1u;port<=(u32)ports;++port) {
   if(!request(hub_addr,hub_mps,0x23u,3u,8u,(u16)port,0,0u,false))
    console_write_line("USB: hub port power request failed.");
  }
  const u32 delay_ms=(u32)hub_descriptor[5]*2u;
  if(!wait_frames((delay_ms+0u)/1u+1u))return false;
 }
 bool found=false;
 for(u32 port=1u;port<=(u32)ports;++port) {
  low_speed=hub_low_speed;
  for(u32 i=0;i<4u;++i)hub_port_status[i]=0;
  if(!request(hub_addr,hub_mps,0xA3u,0u,0u,(u16)port,hub_port_status,4u,true))continue;
  u16 status=(u16)hub_port_status[0]|((u16)hub_port_status[1]<<8);
  u16 change=(u16)hub_port_status[2]|((u16)hub_port_status[3]<<8);
  // A detached hub port still latches C_PORT_CONNECTION. Acknowledge it
  // before the disconnected-port fast path, otherwise the topology poll sees
  // the same stale event forever and repeatedly tears down every HID slot.
  if(change&1u&&!request(hub_addr,hub_mps,0x23u,1u,16u,(u16)port,0,0u,false))
   console_write_line("USB: could not clear hub connection-change flag.");
  if(change&2u)(void)request(hub_addr,hub_mps,0x23u,1u,17u,(u16)port,0,0u,false);
  if(change&0x10u)(void)request(hub_addr,hub_mps,0x23u,1u,20u,(u16)port,0,0u,false);
  if(!(status&1u))continue;
  record.connected_mask|=(u16)(1u<<(port-1u));
  if(!request(hub_addr,hub_mps,0x23u,3u,4u,(u16)port,0,0u,false)) {
   console_write_line("USB: hub port reset request failed.");continue;
  }
  if(!wait_frames(50u))return false;
  for(u32 i=0;i<4u;++i)hub_port_status[i]=0;
  if(!request(hub_addr,hub_mps,0xA3u,0u,0u,(u16)port,hub_port_status,4u,true))continue;
  status=(u16)hub_port_status[0]|((u16)hub_port_status[1]<<8);
  change=(u16)hub_port_status[2]|((u16)hub_port_status[3]<<8);
  if(!(status&1u)||!(status&2u))continue;
  if(change&0x10u)request(hub_addr,hub_mps,0x23u,1u,20u,(u16)port,0,0u,false);
  if(change&1u)request(hub_addr,hub_mps,0x23u,1u,16u,(u16)port,0,0u,false);
  const bool child_low_speed=(status&(1u<<9))!=0;
  low_speed=child_low_speed;
  if(enumerate_current(depth+1u))found=true;
 }
 low_speed=hub_low_speed;
 return found;
}
bool enumerate_current(u32 depth) {
 if(depth>4u||next_address>127u)return false;
 address=0;
 Setup s={0x80u,6u,0x0100u,0u,8u};
 for(u32 i=0;i<8u;++i)descriptor[i]=0;
 if(!control(0u,8u,s,descriptor,8u,true)){console_write_line("USB: device descriptor header request failed.");return false;}
 const u8 mps=descriptor[7];
 if(mps!=8u&&mps!=16u&&mps!=32u&&mps!=64u)return false;
 s.length=18u;
 for(u32 i=0;i<18u;++i)descriptor[i]=0;
 if(!control(0u,mps,s,descriptor,18u,true)||descriptor[0]<18u||descriptor[1]!=1u) {
  console_write_line("USB: full device descriptor request failed.");return false;
 }
 const u8 device_class=descriptor[4];
 const u8 assigned=next_address++;
 if(!request(0u,mps,0u,5u,assigned,0u,0,0u,false)) {
  console_write_line("USB: SET_ADDRESS request failed.");return false;
 }
 if(!wait_frames(3u))return false;
 address=assigned;
 s.type=0x80u;s.request=6u;s.value=0x0200u;s.index=0u;s.length=9u;
 for(u32 i=0;i<9u;++i)descriptor[i]=0;
 if(!control(address,mps,s,descriptor,9u,true)) {
  console_write_line("USB: configuration descriptor header failed.");return false;
 }
 const u32 total=(u32)descriptor[2]|((u32)descriptor[3]<<8);
 if(total<9u||total>sizeof(descriptor))return false;
 s.length=(u16)total;
 for(u32 i=0;i<total;++i)descriptor[i]=0;
 if(!control(address,mps,s,descriptor,total,true)) {
  console_write_line("USB: full configuration descriptor failed.");return false;
 }
 u8 config=0;bool hub_interface=false;
 for(u32 off=0;off+2u<=total;) {
  const u8 n=descriptor[off],type=descriptor[off+1u];
  if(n<2u||off+n>total)return false;
  if(type==2u&&n>=9u)config=descriptor[off+5u];
  else if(type==4u&&n>=9u&&descriptor[off+5u]==9u)hub_interface=true;
  off+=n;
 }
 if(device_class==9u||hub_interface) {
  if(!config||!request(address,mps,0u,9u,config,0u,0,0u,false)) {
   console_write_line("USB: hub SET_CONFIGURATION failed.");return false;
  }
  console_write_line("USB: hub configured; enumerating downstream ports.");
  return scan_hub(address,mps,low_speed,depth);
 }
 return config_storage(address,mps,descriptor,total);
}
bool enumerate(u16 port) {
 if(!reset_port(port))return false;
 return enumerate_current(0u);
}
u8 get_root_connection_mask() {
 u8 mask=0;
 if(in16((u16)(io_base+0x10u))&1u)mask|=1u;
 if(in16((u16)(io_base+0x12u))&1u)mask|=2u;
 return mask;
}
bool hub_topology_changed() {
 for(u32 h=0;h<hub_count;++h) {
  HubRecord& hub=hubs[h];if(!hub.active)continue;
  address=hub.address;low_speed=hub.low_speed;
  for(u32 port=1;port<=(u32)hub.ports;++port) {
   for(u32 b=0;b<4u;++b)hub_port_status[b]=0;
   if(!request(hub.address,hub.mps,0xA3u,0u,0u,(u16)port,hub_port_status,4u,true))continue;
   const u16 status=(u16)hub_port_status[0]|((u16)hub_port_status[1]<<8);
   const u16 change=(u16)hub_port_status[2]|((u16)hub_port_status[3]<<8);
   const bool connected=(status&1u)!=0;
   const bool was_connected=(hub.connected_mask&(1u<<(port-1u)))!=0;
   bool connection_change=false;
   if(change&1u) {
    connection_change=request(hub.address,hub.mps,0x23u,1u,16u,(u16)port,0,0u,false);
   }
   if(connected!=was_connected||connection_change)return true;
  }
 }
 return false;
}
void rescan_uhci_topology() {
 if(hotplug_rescanning||!hc_ready)return;
 hotplug_rescanning=true;
 const u32 old_hid=hid_count,old_hubs=hub_count;
 const bool old_storage=device_ready;
 usb_hid_unregister_controller(USB_HID_UHCI);
 queue.horizontal=1u;queue.element=1u;
 hid_count=0;hub_count=0;device_ready=false;sectors=0;
 next_address=1u;address=0;low_speed=false;storage_address=0u;
 for(u32 i=0;i<MAX_HID_ENDPOINTS;++i)hid_slots[i]={};
 for(u32 i=0;i<MAX_HUBS;++i)hubs[i]={};
 enumerate((u16)(io_base+0x10u));
 enumerate((u16)(io_base+0x12u));
 root_connect_mask=get_root_connection_mask();
 const bool attached=(hid_count>old_hid)||(hub_count>old_hubs)||(device_ready&&!old_storage);
 usb_hid_hotplug_notice(USB_HID_UHCI,attached);
 hotplug_rescanning=false;
}

bool scsi(u32 lba,u8* buffer,bool write){
 if(!device_ready||!buffer||lba>=sectors){
  if(write){
   console_write("UHCI SCSI WRITE rejected before BOT: LBA=");console_write_number(lba);
   console_write(" sectors=");console_write_number(sectors);console_write_line("");
  }
  return false;
 }
 address=storage_address;low_speed=storage_low_speed;
 ep_in=storage_ep_in;ep_out=storage_ep_out;
 ep_in_size=storage_ep_in_size;ep_out_size=storage_ep_out_size;
 toggle_in=storage_toggle_in;toggle_out=storage_toggle_out;
 if(write)for(u32 i=0;i<512u;++i)sector_bounce[i]=buffer[i];
 u8 c[10]={};c[0]=write?0x2Au:0x28u;
 c[2]=(u8)(lba>>24);c[3]=(u8)(lba>>16);c[4]=(u8)(lba>>8);c[5]=(u8)lba;c[8]=1u;
 if(!command(c,10,sector_bounce,512u,!write)){
  if(write){
   console_write("UHCI SCSI WRITE command failed: LBA=");console_write_number(lba);
   console_write(" sectors=");console_write_number(sectors);console_write_line("");
  }
  return false;
 }
 storage_toggle_in=toggle_in;storage_toggle_out=toggle_out;
 if(!write)for(u32 i=0;i<512u;++i)buffer[i]=sector_bounce[i];
 return true;
}
}
bool usb_uhci_shutdown(){
 quiescing=true;hc_ready=false;device_ready=false;
 if(io_base){
  out16(io_base,0u);
  bool halted=false;
  for(u32 spin=0;spin<1000000u;++spin){
   if(in16(io_base+2u)&0x0020u){halted=true;break;}
   if(!(spin&0x3FFu))asm volatile("pause");
  }
  if(!halted)return false;
  out16(io_base+4u,0u);
  out32(io_base+8u,0u);
  out16(io_base+2u,0x003Fu);
 }
 if(controller_device_valid){
  const u16 command=(u16)pci_config_read32(&controller_device,0x04u);
  pci_config_write16(&controller_device,0x04u,(u16)(command&~0x0005u));
 }
 usb_hid_unregister_controller(USB_HID_UHCI);
 device_ready=false;sectors=0;address=0;next_address=1u;
 storage_address=storage_ep_in=storage_ep_out=storage_interface=0;
 storage_toggle_in=storage_toggle_out=0;storage_ep_in_size=storage_ep_out_size=0;storage_ep0_size=8;
 hid_count=hub_count=0;root_connect_mask=0;hotplug_rescanning=false;
 for(u32 i=0;i<MAX_HID_ENDPOINTS;++i)hid_slots[i]={};
 for(u32 i=0;i<MAX_HUBS;++i)hubs[i]={};
 io_base=0;controller_device_valid=false;quiescing=false;return true;
}
bool usb_mass_storage_init(){
 if(io_base||controller_device_valid)return false;
 quiescing=false;device_ready=false;hc_ready=false;sectors=0;address=0;
 next_address=1u;low_speed=false;storage_address=0u;
 hid_count=0;hub_count=0;for(u32 i=0;i<MAX_HID_ENDPOINTS;++i)hid_slots[i]={};
 for(u32 i=0;i<MAX_HUBS;++i)hubs[i]={};
 console_write_line("USB: scanning PCI for UHCI controller...");
 if(!find_controller()){console_write_line("USB: no UHCI controller found.");return false;}
 console_write_line("USB: UHCI controller found; starting schedule...");
 if(!start_controller()){console_write_line("USB: UHCI controller start failed.");return false;}
 console_write_line("USB: scanning root ports and downstream hubs...");
 enumerate((u16)(io_base+0x10u));
 enumerate((u16)(io_base+0x12u));
 root_connect_mask=get_root_connection_mask();
 if(!device_ready&&!hid_count){console_write_line("USB: no compatible storage or HID device initialized.");return false;}
 if(device_ready)console_write_line("USB: mass-storage device ready.");
 console_write("USB HID endpoints scheduled: ");console_write_line(hid_count?"yes":"none");
 return true;
}
bool usb_mass_storage_read(u32 lba,u8* buffer){return scsi(lba,buffer,false);}
bool usb_mass_storage_read_sectors(u32 lba,u32 count,u8* buffer){
 if(!device_ready||!buffer||!count||count>8u||lba>=sectors||count>sectors-lba)return false;
 address=storage_address;low_speed=storage_low_speed;
 ep_in=storage_ep_in;ep_out=storage_ep_out;
 ep_in_size=storage_ep_in_size;ep_out_size=storage_ep_out_size;
 toggle_in=storage_toggle_in;toggle_out=storage_toggle_out;
 u8 c[10]={};c[0]=0x28u;
 c[2]=(u8)(lba>>24);c[3]=(u8)(lba>>16);c[4]=(u8)(lba>>8);c[5]=(u8)lba;
 c[7]=(u8)(count>>8);c[8]=(u8)count;
 const u32 byte_count=count*512u;
 if(!command(c,10,multi_sector_bounce,byte_count,true))return false;
 storage_toggle_in=toggle_in;storage_toggle_out=toggle_out;
 for(u32 i=0;i<byte_count;++i)buffer[i]=multi_sector_bounce[i];
 return true;
}
bool usb_mass_storage_write(u32 lba,const u8* buffer){return scsi(lba,(u8*)buffer,true);}
u32 usb_mass_storage_sector_count(){return device_ready?sectors:0;}

void usb_uhci_poll() {
 if(!hc_ready||quiescing)return;
 for(u32 i=0;i<hid_count;++i) {
  UhciHidSlot& slot=hid_slots[i];if(!slot.active)continue;
  if(slot.td.status&(1u<<23))continue;
  const u32 status=slot.td.status;
  const u32 actual=actual_len(slot.td);
  if(!(status&0x007E0000u)&&actual&&actual<=sizeof(slot.report))
   usb_hid_report(slot.hid_id,slot.report,actual);
  slot.toggle^=1u;
  slot.td.link=1u;
  slot.td.token=token(0x69u,slot.address,(u8)(slot.endpoint&15u),slot.toggle,slot.packet);
  slot.td.buffer=(u32)slot.report;
  slot.td.status=0x18800000u|(slot.low_speed?(1u<<26):0u)|(1u<<24);
  slot.qh.element=(u32)&slot.td&0xFFFFFFF0u;
 }
 const u32 now=service_uptime_ticks();
 if((u32)(now-last_hotplug_tick)>=100u&&!hotplug_rescanning) {
  last_hotplug_tick=now;
  if(get_root_connection_mask()!=root_connect_mask||hub_topology_changed())
   rescan_uhci_topology();
 }
}

