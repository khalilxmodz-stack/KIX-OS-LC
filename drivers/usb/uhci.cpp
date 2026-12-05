#include "block.hpp"
#include "types.hpp"
#include "console.hpp"
#include "pci.hpp"
namespace {
const u32 MAX_TDS=128u,USB_TIMEOUT=6000000u;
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
u16 io_base=0,ep_in_size=0,ep_out_size=0;
u8 address=0,ep_in=0,ep_out=0,toggle_in=0,toggle_out=0;
u32 sectors=0,tag_counter=1;bool hc_ready=false,device_ready=false;
bool low_speed=false,storage_low_speed=false;
u8 next_address=1,storage_address=0,storage_ep_in=0,storage_ep_out=0;
u8 storage_toggle_in=0,storage_toggle_out=0;
u16 storage_ep_in_size=0,storage_ep_out_size=0;
alignas(16) u8 hub_descriptor[16],hub_port_status[4];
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
 for(u32 i=0;i<pci_device_count();++i){
  PciDevice device;if(!pci_device_at(i,&device))continue;
  if(device.class_code!=0x0Cu||device.subclass!=0x03u||device.programming_interface!=0x00u)continue;
  const u32 bar=device.bars[4];if(!(bar&1u))continue;
  io_base=(u16)(bar&0xFFFCu);if(!io_base)continue;
  const u16 command=(u16)pci_config_read32(&device,0x04u);
  pci_config_write16(&device,0x04u,(u16)(command|0x0005u));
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
 u16 v=in16(port);if(!(v&1u)){console_write_line("USB: root port has no connected device.");return false;}
 out16(port,(u16)(v|0x0200u));
 if(!wait_frames(50u)){console_write_line("USB: UHCI frame timer stalled during port reset.");return false;}
 v=in16(port);out16(port,(u16)((v&~0x0200u)|0x0002u));
 if(!wait_frames(10u)){console_write_line("USB: UHCI frame timer stalled after port reset.");return false;}
 v=in16(port);
 if(!(v&1u)){console_write_line("USB: device disconnected during reset.");return false;}
 low_speed=(v&(1u<<8))!=0;
 out16(port,(u16)((v&~0x0200u)|0x000Eu));
 if(!wait_frames(1u)){console_write_line("USB: UHCI frame timer stalled while enabling port.");return false;}
 v=in16(port);
 if(!(v&1u)||!(v&4u)){console_write_line("USB: root port enable bit did not stay set.");return false;}
 out16(port,(u16)(v|0x000Au));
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
bool command(const u8* c,u8 clen,void* data,u32 size,bool input){
 CBW cbw;cbw.signature=CBW_SIG;cbw.tag=tag_counter++;cbw.transfer_length=size;cbw.flags=input?0x80u:0u;cbw.lun=0;cbw.command_length=clen;
 for(u32 i=0;i<16u;++i)cbw.command[i]=i<clen?c[i]:0;
 if(!bulk(ep_out,ep_out_size,&cbw,sizeof(cbw),false))return false;
 if(size&&!bulk(input?ep_in:ep_out,input?ep_in_size:ep_out_size,data,size,input))return false;
 for(u32 i=0;i<13u;++i)csw_data[i]=0;
 if(!bulk(ep_in,ep_in_size,csw_data,13u,true))return false;
 u32 sig=(u32)csw_data[0]|((u32)csw_data[1]<<8)|((u32)csw_data[2]<<16)|((u32)csw_data[3]<<24);
 u32 tag=(u32)csw_data[4]|((u32)csw_data[5]<<8)|((u32)csw_data[6]<<16)|((u32)csw_data[7]<<24);
 u32 residue=(u32)csw_data[8]|((u32)csw_data[9]<<8)|((u32)csw_data[10]<<16)|((u32)csw_data[11]<<24);
 return sig==CSW_SIG&&tag==cbw.tag&&csw_data[12]==0&&residue==0;
}
bool capacity_read(){
 u8 c[10]={0x25u,0,0,0,0,0,0,0,0,0};for(u32 i=0;i<8u;++i)capacity[i]=0;
 if(!command(c,10,capacity,8u,true))return false;
 u32 last=((u32)capacity[0]<<24)|((u32)capacity[1]<<16)|((u32)capacity[2]<<8)|capacity[3];
 u32 size=((u32)capacity[4]<<24)|((u32)capacity[5]<<16)|((u32)capacity[6]<<8)|capacity[7];
 if(size!=512u||last==0xFFFFFFFFu)return false;sectors=last+1u;return sectors!=0;
}
bool config_storage(u8 addr,u8 mps,const u8* cfg,u32 len){
 u8 config=0,iface=0xFFu;bool found_in=false,found_out=false;
 for(u32 off=0;off+2u<=len;){u8 n=cfg[off],type=cfg[off+1u];if(n<2u||off+n>len)return false;
  if(type==2u&&n>=9u)config=cfg[off+5u];
  else if(type==4u&&n>=9u){bool ms=cfg[off+5u]==8u&&cfg[off+6u]==6u&&cfg[off+7u]==0x50u;iface=ms?cfg[off+2u]:0xFFu;found_in=false;found_out=false;}
  else if(type==5u&&n>=7u&&iface!=0xFFu){u8 a=cfg[off+2u];u8 attr=cfg[off+3u]&3u;u16 packet=(u16)cfg[off+4u]|((u16)cfg[off+5u]<<8);
   if(attr==2u&&packet&&packet<=512u){if(a&0x80u){ep_in=a;ep_in_size=packet;found_in=true;}else{ep_out=a;ep_out_size=packet;found_out=true;}}
  }off+=n;
 }
 if(!config||!found_in||!found_out){console_write_line("USB: no BOT bulk IN/OUT endpoints found.");return false;}
 if(!request(addr,mps,0,9u,config,0,0,0,false)){console_write_line("USB: SET_CONFIGURATION failed.");return false;}
 address=addr;toggle_in=0;toggle_out=0;
 if(!capacity_read()){console_write_line("USB: SCSI READ CAPACITY failed.");return false;}
 storage_address=address;storage_low_speed=low_speed;
 storage_ep_in=ep_in;storage_ep_out=ep_out;
 storage_ep_in_size=ep_in_size;storage_ep_out_size=ep_out_size;
 storage_toggle_in=toggle_in;storage_toggle_out=toggle_out;
 device_ready=true;
 console_write_line("USB: BOT mass-storage device enumerated.");
 return true;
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
 if(!ports||ports>8u)return false;
 const u16 characteristics=(u16)hub_descriptor[3]|((u16)hub_descriptor[4]<<8);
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
  if(!(status&1u))continue;
  if(change&1u)request(hub_addr,hub_mps,0x23u,1u,16u,(u16)port,0,0u,false);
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
bool scsi(u32 lba,u8* buffer,bool write){
 if(!device_ready||!buffer||lba>=sectors)return false;
 address=storage_address;low_speed=storage_low_speed;
 ep_in=storage_ep_in;ep_out=storage_ep_out;
 ep_in_size=storage_ep_in_size;ep_out_size=storage_ep_out_size;
 toggle_in=storage_toggle_in;toggle_out=storage_toggle_out;
 if(write)for(u32 i=0;i<512u;++i)sector_bounce[i]=buffer[i];
 u8 c[10]={};c[0]=write?0x2Au:0x28u;
 c[2]=(u8)(lba>>24);c[3]=(u8)(lba>>16);c[4]=(u8)(lba>>8);c[5]=(u8)lba;c[8]=1u;
 if(!command(c,10,sector_bounce,512u,!write))return false;
 storage_toggle_in=toggle_in;storage_toggle_out=toggle_out;
 if(!write)for(u32 i=0;i<512u;++i)buffer[i]=sector_bounce[i];
 return true;
}
}
bool usb_mass_storage_init(){
 device_ready=false;hc_ready=false;sectors=0;address=0;
 next_address=1u;low_speed=false;storage_address=0u;
 console_write_line("USB: scanning PCI for UHCI controller...");
 if(!find_controller()){console_write_line("USB: no UHCI controller found.");return false;}
 console_write_line("USB: UHCI controller found; starting schedule...");
 if(!start_controller()){console_write_line("USB: UHCI controller start failed.");return false;}
 console_write_line("USB: scanning root ports and downstream hubs...");
 enumerate((u16)(io_base+0x10u));
 enumerate((u16)(io_base+0x12u));
 if(!device_ready){console_write_line("USB: no compatible mass-storage device initialized.");return false;}
 console_write_line("USB: mass-storage device ready.");
 return true;
}
bool usb_mass_storage_read(u32 lba,u8* buffer){return scsi(lba,buffer,false);}
bool usb_mass_storage_write(u32 lba,const u8* buffer){return scsi(lba,(u8*)buffer,true);}
u32 usb_mass_storage_sector_count(){return device_ready?sectors:0;}
