#include "network.hpp"
#include "rtl8139.hpp"
#include "pci.hpp"
#include "driver.hpp"
#include "console.hpp"
#include "service.hpp"
namespace {
const u32 MAX_FRAME=1536u,ARP_CACHE_SIZE=8u,ICMP_ID=0x4B58u;
struct ArpEntry{u32 ip;u8 mac[6];bool valid;};
ArpEntry arp_cache[ARP_CACHE_SIZE];u32 local_ip=0,netmask=0,gateway=0,icmp_sequence=1,ping_target=0;
u16 ping_sequence=0;bool ping_waiting=false,ping_received=false;
u16 read16(const u8* p){return(u16)(((u16)p[0]<<8)|p[1]);}
u32 read32(const u8* p){return((u32)p[0]<<24)|((u32)p[1]<<16)|((u32)p[2]<<8)|p[3];}
void write16(u8* p,u16 v){p[0]=(u8)(v>>8);p[1]=(u8)v;}
void write32(u8* p,u32 v){p[0]=(u8)(v>>24);p[1]=(u8)(v>>16);p[2]=(u8)(v>>8);p[3]=(u8)v;}
u16 checksum(const u8* data,u32 length){
 u32 sum=0;u32 i=0;
 while(i+1u<length){sum+=((u32)data[i]<<8)|data[i+1u];i+=2u;}
 if(i<length)sum+=(u32)data[i]<<8;
 while(sum>>16)sum=(sum&0xFFFFu)+(sum>>16);
 return(u16)~sum;
}
bool same_mac(const u8* a,const u8* b){for(u32 i=0;i<6u;++i)if(a[i]!=b[i])return false;return true;}
void copy_mac(u8* dst,const u8* src){for(u32 i=0;i<6u;++i)dst[i]=src[i];}
void print_number(u32 v){char digits[11];u32 n=0;if(!v){console_put_char('0');return;}while(v&&n<10u){digits[n++]=(char)('0'+v%10u);v/=10u;}while(n)console_put_char(digits[--n]);}
void print_ip(u32 ip){console_write("");print_number((ip>>24)&255u);console_put_char('.');print_number((ip>>16)&255u);console_put_char('.');print_number((ip>>8)&255u);console_put_char('.');print_number(ip&255u);}
bool parse_ip(const char* text,u32* result){
 if(!text||!result)return false;u32 value=0,part=0,digits=0,count=0;
 for(;;){char c=*text++;
  if(c>='0'&&c<='9'){part=part*10u+(u32)(c-'0');if(part>255u)return false;++digits;}
  else if(c=='.'||c==0){if(!digits||count>=4u)return false;value=(value<<8)|part;++count;part=0;digits=0;if(!c)break;}
  else return false;
 }
 if(count!=4u)return false;*result=value;return true;
}
char* token(char*& p){
 while(*p==' ')++p;if(!*p)return p;char* out=p;while(*p&&*p!=' ')++p;if(*p)*p++=0;return out;
}
bool send_frame(const u8* data,u32 length){return rtl8139_send(data,length);}
ArpEntry* find_arp(u32 ip){for(u32 i=0;i<ARP_CACHE_SIZE;++i)if(arp_cache[i].valid&&arp_cache[i].ip==ip)return &arp_cache[i];return 0;}
void cache_arp(u32 ip,const u8* mac){
 if(!ip||!mac)return;ArpEntry* e=find_arp(ip);
 if(!e){for(u32 i=0;i<ARP_CACHE_SIZE;++i)if(!arp_cache[i].valid){e=&arp_cache[i];break;}}
 if(!e)e=&arp_cache[ip%ARP_CACHE_SIZE];e->ip=ip;copy_mac(e->mac,mac);e->valid=true;
}
void send_arp(u32 target_ip,bool reply,const u8* target_mac){
 if(!rtl8139_ready()||!local_ip)return;u8 f[42];for(u32 i=0;i<42u;++i)f[i]=0;
 const u8* mac=rtl8139_mac();for(u32 i=0;i<6u;++i)f[i]=reply?target_mac[i]:0xFFu;copy_mac(f+6,mac);
 write16(f+12,0x0806u);write16(f+14,1u);write16(f+16,0x0800u);f[18]=6;f[19]=4;write16(f+20,reply?2u:1u);
 copy_mac(f+22,mac);write32(f+28,local_ip);
 if(reply){copy_mac(f+32,target_mac);write32(f+38,target_ip);}
 else{write32(f+38,target_ip);}
 send_frame(f,sizeof(f));
}
void show_network(){
 console_write("Network driver: ");console_write_line(network_ready()?"RTL8139 active":"no supported NIC");
 if(!network_ready())return;
 console_write("MAC: ");const u8* m=rtl8139_mac();const char h[]="0123456789ABCDEF";
 for(u32 i=0;i<6u;++i){if(i)console_put_char(':');console_put_char(h[m[i]>>4]);console_put_char(h[m[i]&15u]);}console_write_line("");
 if(!local_ip)console_write_line("IPv4: not configured (use net config IP MASK GATEWAY)");
 else{console_write("IPv4: ");print_ip(local_ip);console_write_line("");console_write("Mask: ");print_ip(netmask);console_write_line("");console_write("Gateway: ");print_ip(gateway);console_write_line("");}
}
bool resolve_arp(u32 ip,u8* mac){
 ArpEntry* e=find_arp(ip);if(e){copy_mac(mac,e->mac);return true;}
 send_arp(ip,false,0);const u32 start=service_uptime_ticks();
 while(service_uptime_ticks()-start<300u){network_poll();e=find_arp(ip);if(e){copy_mac(mac,e->mac);return true;}}
 return false;
}
void send_ipv4_echo(u32 target,const u8* target_mac,u16 sequence){
 u8 f[14u+20u+40u];for(u32 i=0;i<sizeof(f);++i)f[i]=0;
 copy_mac(f,target_mac);copy_mac(f+6,rtl8139_mac());write16(f+12,0x0800u);
 u8* ip=f+14;ip[0]=0x45;write16(ip+2,60u);write16(ip+4,(u16)icmp_sequence++);write16(ip+6,0x4000u);ip[8]=64;ip[9]=1;write32(ip+12,local_ip);write32(ip+16,target);write16(ip+10,checksum(ip,20u));
 u8* icmp=ip+20;icmp[0]=8;icmp[1]=0;write16(icmp+2,0);write16(icmp+4,(u16)ICMP_ID);write16(icmp+6,sequence);
 for(u32 i=8;i<40u;++i)icmp[i]=(u8)(i^0x5Au);write16(icmp+2,checksum(icmp,40u));
 ping_target=target;ping_sequence=sequence;ping_waiting=true;ping_received=false;send_frame(f,sizeof(f));
}
bool ping(u32 destination){
 if(!network_ready()){console_write_line("net ping: no RTL8139 adapter.");return false;}
 if(!local_ip){console_write_line("net ping: configure IPv4 first.");return false;}
 const u32 next_hop=((destination&netmask)==(local_ip&netmask))?destination:gateway;
 if(!next_hop){console_write_line("net ping: no gateway configured for remote address.");return false;}
 u8 mac[6];if(!resolve_arp(next_hop,mac)){console_write_line("net ping: ARP resolution timed out.");return false;}
 send_ipv4_echo(destination,mac,(u16)icmp_sequence);
 const u32 start=service_uptime_ticks();
 while(service_uptime_ticks()-start<300u&&!ping_received)network_poll();
 ping_waiting=false;
 if(ping_received){console_write("Reply from ");print_ip(destination);console_write_line(": 32 bytes (ICMP).");return true;}
 console_write("Request timed out for ");print_ip(destination);console_write_line("");return false;
}
}
bool network_init(){
 pci_init();driver_manager_init();for(u32 i=0;i<ARP_CACHE_SIZE;++i)arp_cache[i]={};
 local_ip=netmask=gateway=0;ping_waiting=ping_received=false;
 console_write("PCI: ");print_number(pci_device_count());console_write_line(" devices enumerated.");
 driver_register("RTL8139 Ethernet","network",rtl8139_init);driver_start_all();
 if(rtl8139_ready())console_write_line("Network stack: Ethernet/ARP/IPv4/ICMP initialized (polling).");
 else console_write_line("Network stack: no supported RTL8139 adapter.");
 return rtl8139_ready();
}
bool network_ready(){return rtl8139_ready();}
void network_poll(){rtl8139_poll();}
void network_receive_frame(const u8* frame,u32 length){
 if(!frame||length<14u)return;const u16 type=read16(frame+12);
 if(type==0x0806u&&length>=42u){
  const u8* a=frame+14;if(read16(a)!=1u||read16(a+2)!=0x0800u||a[4]!=6u||a[5]!=4u)return;
  const u16 operation=read16(a+6);const u32 sender_ip=read32(a+14),target_ip=read32(a+24);
  const u8* sender_mac=a+8;if(sender_ip)cache_arp(sender_ip,sender_mac);
  if(operation==1u&&local_ip&&target_ip==local_ip)send_arp(sender_ip,true,sender_mac);
  return;
 }
 if(type!=0x0800u||length<34u)return;
 const u8* ip=frame+14;const u32 ihl=(u32)(ip[0]&15u)*4u;const u32 total=read16(ip+2);
 if((ip[0]>>4)!=4u||ihl<20u||total<ihl+8u||total>length-14u||checksum(ip,ihl)!=0)return;
 if(read32(ip+16)!=local_ip||ip[9]!=1u||(read16(ip+6)&0x1FFFu))return;
 const u8* icmp=ip+ihl;const u32 icmp_len=total-ihl;if(checksum(icmp,icmp_len)!=0)return;
 const u32 source=read32(ip+12);
 if(icmp[0]==0u&&icmp_len>=8u&&ping_waiting&&source==ping_target&&read16(icmp+4)==ICMP_ID&&read16(icmp+6)==ping_sequence)ping_received=true;
 if(icmp[0]==8u&&icmp_len<=MAX_FRAME-14u-ihl){
  u8 out[MAX_FRAME];const u8* local_mac=rtl8139_mac();
  copy_mac(out,frame+6);copy_mac(out+6,local_mac);write16(out+12,0x0800u);
  u8* out_ip=out+14;for(u32 i=0;i<ihl;++i)out_ip[i]=ip[i];
  write32(out_ip+12,local_ip);write32(out_ip+16,source);out_ip[8]=64;write16(out_ip+10,0);write16(out_ip+10,checksum(out_ip,ihl));
  u8* out_icmp=out_ip+ihl;for(u32 i=0;i<icmp_len;++i)out_icmp[i]=icmp[i];
  out_icmp[0]=0;write16(out_icmp+2,0);write16(out_icmp+2,checksum(out_icmp,icmp_len));
  send_frame(out,14u+total);
 }
}
void network_command(char* arguments){
 if(!arguments)arguments=(char*)"";
 char* p=arguments;char* action=token(p);
 if(!*action||action[0]==0||action[0]=='\0'){show_network();return;}
 if(action[0]=='i'&&action[1]=='n'&&action[2]=='f'&&action[3]=='o'&&action[4]==0){show_network();return;}
 if(action[0]=='d'&&action[1]=='r'&&action[2]=='i'&&action[3]=='v'&&action[4]=='e'&&action[5]=='r'&&action[6]=='s'&&action[7]==0){driver_list();return;}
 if(action[0]=='p'&&action[1]=='o'&&action[2]=='l'&&action[3]=='l'&&action[4]==0){network_poll();console_write_line("Network receive queue polled.");return;}
 if(action[0]=='c'&&action[1]=='o'&&action[2]=='n'&&action[3]=='f'&&action[4]=='i'&&action[5]=='g'&&action[6]==0){
  char* ip=token(p);char* mask=token(p);char* gw=token(p);u32 a=0,b=0,c=0;
  if(!parse_ip(ip,&a)||!parse_ip(mask,&b)||!parse_ip(gw,&c)||!a||!b){console_write_line("Usage: net config IP MASK GATEWAY");return;}
  local_ip=a;netmask=b;gateway=c;console_write_line("IPv4 configuration applied (RAM only).");return;
 }
 if(action[0]=='p'&&action[1]=='i'&&action[2]=='n'&&action[3]=='g'&&action[4]==0){
  u32 ip=0;char* target=token(p);if(!parse_ip(target,&ip)){console_write_line("Usage: net ping A.B.C.D");return;}ping(ip);return;
 }
 console_write_line("Usage: net info | net drivers | net poll | net config IP MASK GATEWAY | net ping IP");
}
