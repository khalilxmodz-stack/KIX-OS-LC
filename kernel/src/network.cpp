#include "network.hpp"
#include "ethernet.hpp"
#include "pci.hpp"
#include "driver.hpp"
#include "console.hpp"
#include "service.hpp"
#include "block.hpp"
namespace {
const u32 MAX_FRAME=1536u,ARP_CACHE_SIZE=8u,IP_HEADER=20u,UDP_MAX_DATA=1400u,TCP_RX_SIZE=1024u;
const u16 DHCP_CLIENT_PORT=68u,DHCP_SERVER_PORT=67u,TCP_LOCAL_PORT=49152u;
const u32 DHCP_MAGIC=0x63825363u,ICMP_ID=0x4B58u;
struct ArpEntry{u32 ip;u8 mac[6];bool valid;};
struct TcpSocket{u32 remote_ip,send_next,recv_next,last_ack;u16 local_port,remote_port;u8 state;bool acked,reset;u8 rx[TCP_RX_SIZE];u32 rx_length;};
ArpEntry arp_cache[ARP_CACHE_SIZE];TcpSocket tcp_socket;
u32 local_ip=0,netmask=0,gateway=0,dns_server=0,icmp_sequence=1,ping_target=0,dhcp_xid=0,offered_ip=0,dhcp_server=0;
u16 ping_sequence=0,next_ephemeral=TCP_LOCAL_PORT;
bool ping_waiting=false,ping_received=false,dhcp_offer=false,dhcp_ack=false;
u16 udp_source_port=0,udp_destination_port=0;u32 udp_source_ip=0;u8 udp_last[UDP_MAX_DATA];u32 udp_last_length=0;bool udp_received=false;
u16 read16(const u8* p){return(u16)(((u16)p[0]<<8)|p[1]);}
u32 read32(const u8* p){return((u32)p[0]<<24)|((u32)p[1]<<16)|((u32)p[2]<<8)|p[3];}
void write16(u8* p,u16 v){p[0]=(u8)(v>>8);p[1]=(u8)v;}
void write32(u8* p,u32 v){p[0]=(u8)(v>>24);p[1]=(u8)(v>>16);p[2]=(u8)(v>>8);p[3]=(u8)v;}
u32 checksum_add(u32 sum,const u8* data,u32 length){
 u32 i=0;while(i+1u<length){sum+=((u32)data[i]<<8)|data[i+1u];i+=2u;}if(i<length)sum+=(u32)data[i]<<8;return sum;
}
u16 checksum_finish(u32 sum){while(sum>>16)sum=(sum&0xFFFFu)+(sum>>16);return(u16)~sum;}
u16 checksum(const u8* data,u32 length){return checksum_finish(checksum_add(0,data,length));}
u16 transport_checksum(u32 source,u32 destination,u8 protocol,const u8* data,u32 length){
 u8 pseudo[12];write32(pseudo,source);write32(pseudo+4,destination);pseudo[8]=0;pseudo[9]=protocol;write16(pseudo+10,(u16)length);
 return checksum_finish(checksum_add(checksum_add(0,pseudo,12u),data,length));
}
void copy_mac(u8* dst,const u8* src){for(u32 i=0;i<6u;++i)dst[i]=src[i];}
bool equals(const char* a,const char* b){if(!a||!b)return false;while(*a&&*b){if(*a++!=*b++)return false;}return *a==0&&*b==0;}
void print_number(u32 v){char digits[11];u32 n=0;if(!v){console_put_char('0');return;}while(v&&n<10u){digits[n++]=(char)('0'+v%10u);v/=10u;}while(n)console_put_char(digits[--n]);}
void print_ip(u32 ip){print_number((ip>>24)&255u);console_put_char('.');print_number((ip>>16)&255u);console_put_char('.');print_number((ip>>8)&255u);console_put_char('.');print_number(ip&255u);}
void print_text(const u8* data,u32 length){for(u32 i=0;i<length;++i){u8 c=data[i];console_put_char((c>=32u&&c<=126u)?(char)c:'.');}}
bool parse_ip(const char* text,u32* result){
 if(!text||!result)return false;u32 value=0,part=0,digits=0,count=0;
 for(;;){char c=*text++;
  if(c>='0'&&c<='9'){if(part>25u||(part==25u&&(u32)(c-'0')>5u))return false;part=part*10u+(u32)(c-'0');++digits;}
  else if(c=='.'||c==0){if(!digits||count>=4u)return false;value=(value<<8)|part;++count;part=0;digits=0;if(!c)break;}
  else return false;
 }
 if(count!=4u)return false;*result=value;return true;
}
bool parse_port(const char* text,u16* port){u32 v=0;if(!text||!*text||!port)return false;while(*text){if(*text<'0'||*text>'9')return false;v=v*10u+(u32)(*text++-'0');if(v>65535u)return false;}if(!v)return false;*port=(u16)v;return true;}
char* token(char*& p){while(*p==' ')++p;if(!*p)return p;char* out=p;while(*p&&*p!=' ')++p;if(*p)*p++=0;return out;}
bool send_frame(const u8* data,u32 length){return ethernet_send(data,length);}
ArpEntry* find_arp(u32 ip){for(u32 i=0;i<ARP_CACHE_SIZE;++i)if(arp_cache[i].valid&&arp_cache[i].ip==ip)return &arp_cache[i];return 0;}
void cache_arp(u32 ip,const u8* mac){
 if(!ip||!mac)return;ArpEntry* e=find_arp(ip);
 if(!e){for(u32 i=0;i<ARP_CACHE_SIZE;++i)if(!arp_cache[i].valid){e=&arp_cache[i];break;}}
 if(!e)e=&arp_cache[ip%ARP_CACHE_SIZE];e->ip=ip;copy_mac(e->mac,mac);e->valid=true;
}
void send_arp(u32 target_ip,bool reply,const u8* target_mac){
 if(!ethernet_ready())return;if(reply&&!target_mac)return;
 u8 f[42];for(u32 i=0;i<42u;++i)f[i]=0;
 const u8* mac=ethernet_mac();for(u32 i=0;i<6u;++i)f[i]=reply?target_mac[i]:0xFFu;copy_mac(f+6,mac);
 write16(f+12,0x0806u);write16(f+14,1u);write16(f+16,0x0800u);f[18]=6;f[19]=4;write16(f+20,reply?2u:1u);
 copy_mac(f+22,mac);write32(f+28,local_ip);
 if(reply){copy_mac(f+32,target_mac);write32(f+38,target_ip);}else write32(f+38,target_ip);
 send_frame(f,sizeof(f));
}
bool resolve_arp(u32 ip,u8* mac){
 ArpEntry* e=find_arp(ip);if(e){copy_mac(mac,e->mac);return true;}
 send_arp(ip,false,0);const u32 start=service_uptime_ticks();
 u32 spins=0;while(service_uptime_ticks()-start<300u&&spins++<3000000u){network_poll();e=find_arp(ip);if(e){copy_mac(mac,e->mac);return true;}}
 return false;
}
bool ipv4_send(u32 destination,u8 protocol,const u8* payload,u32 length){
 if(!ethernet_ready()||!local_ip||!payload||length>MAX_FRAME-14u-IP_HEADER)return false;
 const u32 next_hop=((destination&netmask)==(local_ip&netmask))?destination:gateway;
 if(!next_hop)return false;u8 mac[6];if(!resolve_arp(next_hop,mac))return false;
 u8 frame[MAX_FRAME];for(u32 i=0;i<14u+IP_HEADER+length;++i)frame[i]=0;
 copy_mac(frame,mac);copy_mac(frame+6,ethernet_mac());write16(frame+12,0x0800u);
 u8* ip=frame+14;ip[0]=0x45;write16(ip+2,(u16)(IP_HEADER+length));write16(ip+4,(u16)icmp_sequence++);
 write16(ip+6,0x4000u);ip[8]=64;ip[9]=protocol;write32(ip+12,local_ip);write32(ip+16,destination);write16(ip+10,checksum(ip,IP_HEADER));
 for(u32 i=0;i<length;++i)frame[14u+IP_HEADER+i]=payload[i];
 return send_frame(frame,14u+IP_HEADER+length);
}
bool udp_send_raw(u32 source_ip,u32 destination_ip,u16 source_port,u16 destination_port,const u8* data,u32 length,bool broadcast){
 if(!ethernet_ready()||length>UDP_MAX_DATA||(!data&&length))return false;
 u8 segment[8u+UDP_MAX_DATA];write16(segment,source_port);write16(segment+2,destination_port);write16(segment+4,(u16)(8u+length));write16(segment+6,0);
 for(u32 i=0;i<length;++i)segment[8u+i]=data[i];
 if(source_ip&&destination_ip!=0xFFFFFFFFu){u16 sum=transport_checksum(source_ip,destination_ip,17u,segment,8u+length);write16(segment+6,sum?sum:0xFFFFu);}
 if(broadcast||destination_ip==0xFFFFFFFFu){
  u8 frame[14u+20u+8u+UDP_MAX_DATA];u32 total=14u+20u+8u+length;
  for(u32 i=0;i<total;++i)frame[i]=0;
  for(u32 i=0;i<6u;++i)frame[i]=0xFFu;copy_mac(frame+6,ethernet_mac());write16(frame+12,0x0800u);
  u8* ip=frame+14;ip[0]=0x45;write16(ip+2,(u16)(20u+8u+length));write16(ip+4,(u16)icmp_sequence++);write16(ip+6,0x4000u);ip[8]=64;ip[9]=17;write32(ip+12,source_ip);write32(ip+16,destination_ip);write16(ip+10,checksum(ip,20u));
  for(u32 i=0;i<8u+length;++i)frame[34u+i]=segment[i];return send_frame(frame,total);
 }
 return ipv4_send(destination_ip,17u,segment,8u+length);
}
bool udp_send(u32 destination,u16 source_port,u16 dest_port,const u8* data,u32 length){
 return udp_send_raw(local_ip,destination,source_port,dest_port,data,length,false);
}
void show_network(){
 console_write("Network driver: ");console_write_line(network_ready()?"Ethernet adapter active":"no supported NIC");
 if(!network_ready())return;
 console_write("MAC: ");const u8* m=ethernet_mac();const char h[]="0123456789ABCDEF";
 for(u32 i=0;i<6u;++i){if(i)console_put_char(':');console_put_char(h[m[i]>>4]);console_put_char(h[m[i]&15u]);}console_write_line("");
 if(!local_ip)console_write_line("IPv4: not configured (use net dhcp or net config)");
 else{console_write("IPv4: ");print_ip(local_ip);console_write_line("");console_write("Mask: ");print_ip(netmask);console_write_line("");console_write("Gateway: ");print_ip(gateway);console_write_line("");if(dns_server){console_write("DNS: ");print_ip(dns_server);console_write_line("");}}
 console_write("TCP: ");console_write_line(tcp_socket.state==4u?"ESTABLISHED":tcp_socket.state==1u?"SYN-SENT":tcp_socket.state==5u?"CLOSE-WAIT":tcp_socket.state==6u?"CLOSED/FIN":"IDLE");
 console_write("NIC RX packets/errors: ");print_number(ethernet_rx_packets());console_put_char('/');print_number(ethernet_rx_errors());console_write_line("");
 console_write("NIC TX packets/errors: ");print_number(ethernet_tx_packets());console_put_char('/');print_number(ethernet_tx_errors());console_write_line("");
 console_write("RTL8139 CR/CBR/ISR: ");print_number(ethernet_status());console_put_char('/');print_number(ethernet_rx_cursor_value());console_put_char('/');print_number(ethernet_interrupt_status());console_write_line("");
 console_write("RTL8139 RCR/RxMissed: ");print_number(ethernet_rx_config());console_put_char('/');print_number(ethernet_rx_missed());console_write_line("");
}
void send_ipv4_echo(u32 target,const u8* target_mac,u16 sequence){
 u8 f[14u+20u+40u];for(u32 i=0;i<sizeof(f);++i)f[i]=0;
 copy_mac(f,target_mac);copy_mac(f+6,ethernet_mac());write16(f+12,0x0800u);
 u8* ip=f+14;ip[0]=0x45;write16(ip+2,60u);write16(ip+4,(u16)icmp_sequence++);write16(ip+6,0x4000u);ip[8]=64;ip[9]=1;write32(ip+12,local_ip);write32(ip+16,target);write16(ip+10,checksum(ip,20u));
 u8* icmp=ip+20;icmp[0]=8;icmp[1]=0;write16(icmp+2,0);write16(icmp+4,(u16)ICMP_ID);write16(icmp+6,sequence);
 for(u32 i=8;i<40u;++i)icmp[i]=(u8)(i^0x5Au);write16(icmp+2,checksum(icmp,40u));
 ping_target=target;ping_sequence=sequence;ping_waiting=true;ping_received=false;send_frame(f,sizeof(f));
}
bool ping(u32 destination){
 if(!network_ready()||!local_ip){console_write_line("net ping: configure or acquire IPv4 first.");return false;}
 const u32 next_hop=((destination&netmask)==(local_ip&netmask))?destination:gateway;
 if(!next_hop){console_write_line("net ping: no gateway configured.");return false;}
 u8 mac[6];if(!resolve_arp(next_hop,mac)){console_write_line("net ping: ARP resolution timed out.");return false;}
 send_ipv4_echo(destination,mac,(u16)icmp_sequence);
 const u32 start=service_uptime_ticks();while(service_uptime_ticks()-start<300u&&!ping_received)network_poll();
 ping_waiting=false;if(ping_received){console_write("Reply from ");print_ip(destination);console_write_line(": 32 bytes (ICMP).");return true;}
 console_write("Request timed out for ");print_ip(destination);console_write_line("");return false;
}
void dhcp_options(u8* out,u32* length,u8 message){
 u32 n=0;out[n++]=53;out[n++]=1;out[n++]=message;
 out[n++]=61;out[n++]=7;out[n++]=1;const u8* mac=ethernet_mac();for(u32 i=0;i<6u;++i)out[n++]=mac[i];
 if(message==1u){out[n++]=55;out[n++]=5;out[n++]=1;out[n++]=3;out[n++]=6;out[n++]=51;out[n++]=54;}
 else{
  out[n++]=50;out[n++]=4;write32(out+n,offered_ip);n+=4;
  out[n++]=54;out[n++]=4;write32(out+n,dhcp_server);n+=4;
  out[n++]=55;out[n++]=4;out[n++]=1;out[n++]=3;out[n++]=6;out[n++]=51;
 }
 out[n++]=255;*length=n;
}
bool dhcp_send(u8 message){
 u8 packet[320];for(u32 i=0;i<sizeof(packet);++i)packet[i]=0;
 packet[0]=1;packet[1]=1;packet[2]=6;write32(packet+4,dhcp_xid);write16(packet+10,0x8000u);
 const u8* mac=ethernet_mac();for(u32 i=0;i<6u;++i)packet[28u+i]=mac[i];
 write32(packet+236,DHCP_MAGIC);u32 options=0;dhcp_options(packet+240,&options,message);
 return udp_send_raw(local_ip,0xFFFFFFFFu,DHCP_CLIENT_PORT,DHCP_SERVER_PORT,packet,240u+options,true);
}
void dhcp_input(const u8* data,u32 length){
 if(length<240u||data[0]!=2u||data[1]!=1u||data[2]!=6u||read32(data+4)!=dhcp_xid||read32(data+236)!=DHCP_MAGIC)return;
 const u8* mac=ethernet_mac();for(u32 i=0;i<6u;++i)if(data[28u+i]!=mac[i])return;
 const u32 yiaddr=read32(data+16);u8 type=0;u32 server=0,mask=0,router=0,dns=0;
 u32 off=240u;
 while(off<length){u8 option=data[off++];if(option==255u)break;if(option==0u)continue;if(off>=length)break;
  u8 n=data[off++];if(n>length-off)break;const u8* v=data+off;
  if(option==53u&&n==1u)type=v[0];else if(option==54u&&n==4u)server=read32(v);
  else if(option==1u&&n==4u)mask=read32(v);else if(option==3u&&n>=4u)router=read32(v);
  else if(option==6u&&n>=4u)dns=read32(v);
  off+=n;
 }
 if(type==2u&&yiaddr&&server){offered_ip=yiaddr;dhcp_server=server;netmask=mask;gateway=router;dns_server=dns;dhcp_offer=true;}
 else if(type==5u&&yiaddr){local_ip=yiaddr;netmask=mask?mask:netmask;gateway=router?router:gateway;dns_server=dns?dns:dns_server;dhcp_ack=true;}
}
bool dhcp_client(){
 if(!ethernet_ready()){console_write_line("DHCP: no Ethernet adapter.");return false;}
 dhcp_xid=0x4B580000u^(service_uptime_ticks()<<8)^((u32)ethernet_mac()[5]<<16);
 if(!dhcp_xid)dhcp_xid=1;dhcp_offer=dhcp_ack=false;offered_ip=dhcp_server=0;
 local_ip=0;netmask=gateway=dns_server=0;
 if(!dhcp_send(1u)){console_write_line("DHCP: DISCOVER transmit failed.");return false;}
 console_write_line("DHCP: DISCOVER sent.");u32 start=service_uptime_ticks();
 while(service_uptime_ticks()-start<500u&&!dhcp_offer)network_poll();
 if(!dhcp_offer){console_write("DHCP: no offer; NIC RX/TX packets ");print_number(ethernet_rx_packets());console_put_char('/');print_number(ethernet_tx_packets());console_write_line("");
  console_write("DHCP: CR/CBR/ISR ");print_number(ethernet_status());console_put_char('/');print_number(ethernet_rx_cursor_value());console_put_char('/');print_number(ethernet_interrupt_status());console_write_line("");
  console_write("DHCP: RCR/RxMissed ");print_number(ethernet_rx_config());console_put_char('/');print_number(ethernet_rx_missed());console_write_line("");
  console_write("DHCP: poll/empty/CBR/consumer ");print_number(ethernet_poll_calls());console_put_char('/');print_number(ethernet_poll_empty());console_put_char('/');print_number(ethernet_rx_cursor());console_put_char('/');print_number(ethernet_rx_cursor_value());console_write_line("");
  console_write("DHCP: header/status/size ");print_number(ethernet_last_rx_status());console_put_char('/');print_number(ethernet_last_rx_size());console_write_line("");return false;}
 if(!dhcp_send(3u)){console_write_line("DHCP: REQUEST transmit failed.");return false;}
 console_write_line("DHCP: REQUEST sent.");start=service_uptime_ticks();
 while(service_uptime_ticks()-start<500u&&!dhcp_ack)network_poll();
 if(!dhcp_ack){console_write_line("DHCP: request was not acknowledged.");local_ip=0;return false;}
 console_write("DHCP: lease acquired: ");print_ip(local_ip);console_write_line("");return true;
}
void udp_input(u32 source,u32 destination,const u8* data,u32 length){
 if(length<8u)return;u16 source_port=read16(data),dest_port=read16(data+2),size=read16(data+4),sum=read16(data+6);
 if(size<8u||size>length||size>8u+UDP_MAX_DATA)return;
 if(sum&&transport_checksum(source,destination,17u,data,size)!=0)return;
 const u8* payload=data+8;u32 payload_len=size-8u;
 if(dest_port==DHCP_CLIENT_PORT&&source_port==DHCP_SERVER_PORT){dhcp_input(payload,payload_len);return;}
 udp_source_ip=source;udp_source_port=source_port;udp_destination_port=dest_port;udp_last_length=payload_len;udp_received=true;
 for(u32 i=0;i<payload_len;++i)udp_last[i]=payload[i];
}
u16 tcp_checksum(u32 source,u32 destination,const u8* segment,u32 length){return transport_checksum(source,destination,6u,segment,length);}
bool tcp_send_segment(u8 flags,const u8* payload,u32 length,u32 sequence){
 if(!tcp_socket.remote_ip||length>512u)return false;u8 segment[20u+512u];for(u32 i=0;i<20u+length;++i)segment[i]=0;
 write16(segment,tcp_socket.local_port);write16(segment+2,tcp_socket.remote_port);write32(segment+4,sequence);write32(segment+8,tcp_socket.recv_next);
 segment[12]=0x50;segment[13]=flags;const u32 available=TCP_RX_SIZE-tcp_socket.rx_length;write16(segment+14,(u16)(available>65535u?65535u:available));
 for(u32 i=0;i<length;++i)segment[20u+i]=payload[i];
 write16(segment+16,tcp_checksum(local_ip,tcp_socket.remote_ip,segment,20u+length));
 return ipv4_send(tcp_socket.remote_ip,6u,segment,20u+length);
}
void tcp_input(u32 source,u32 destination,const u8* segment,u32 length){
 if(length<20u)return;const u32 header=(u32)(segment[12]>>4)*4u;if(header<20u||header>length)return;
 if(tcp_checksum(source,destination,segment,length)!=0)return;
 if(tcp_socket.state==0u||read16(segment)!=tcp_socket.remote_port||read16(segment+2)!=tcp_socket.local_port||source!=tcp_socket.remote_ip)return;
 const u8 flags=segment[13];const u32 seq=read32(segment+4),ack=read32(segment+8),payload_len=length-header;
 if(flags&0x04u){tcp_socket.reset=true;tcp_socket.state=0;return;}
 if((flags&0x12u)==0x12u&&tcp_socket.state==1u&&ack==tcp_socket.send_next){
  tcp_socket.recv_next=seq+1u;tcp_socket.last_ack=ack;tcp_socket.acked=true;tcp_socket.state=4u;
  tcp_send_segment(0x10u,0,0,tcp_socket.send_next);return;
 }
 if(tcp_socket.state<4u)return;
 if((flags&0x10u)&&ack>=tcp_socket.last_ack){tcp_socket.last_ack=ack;tcp_socket.acked=true;}
 if(payload_len&&seq==tcp_socket.recv_next){
  const u32 available=TCP_RX_SIZE-tcp_socket.rx_length;
  u32 copy=payload_len;if(copy>available)copy=available;
  for(u32 i=0;i<copy;++i)tcp_socket.rx[tcp_socket.rx_length++]=segment[header+i];
  // Acknowledge only bytes copied into the receive buffer; let the peer retry the rest.
  tcp_socket.recv_next+=copy;
  tcp_send_segment(0x10u,0,0,tcp_socket.send_next);
 }
 if(flags&0x01u){if(seq+payload_len==tcp_socket.recv_next)++tcp_socket.recv_next;tcp_send_segment(0x10u,0,0,tcp_socket.send_next);if(tcp_socket.state==4u)tcp_socket.state=5u;}
}
bool tcp_connect(u32 ip,u16 port){
 if(!network_ready()||!local_ip)return false;
 if(tcp_socket.state==1u||tcp_socket.state==4u)return false;
 u8 mac[6];if(!resolve_arp(((ip&netmask)==(local_ip&netmask))?ip:gateway,mac))return false;
 tcp_socket={};tcp_socket.remote_ip=ip;tcp_socket.local_port=next_ephemeral++;if(next_ephemeral<49152u)next_ephemeral=49152u;
 tcp_socket.remote_port=port;tcp_socket.send_next=0x4B580000u^service_uptime_ticks()^local_ip;tcp_socket.last_ack=tcp_socket.send_next;
 tcp_socket.state=1u;tcp_socket.acked=false;
 const u32 syn_sequence=tcp_socket.send_next;
 if(!tcp_send_segment(0x02u,0,0,syn_sequence))return false;
 ++tcp_socket.send_next;
 for(u32 attempt=0;attempt<3u&&tcp_socket.state==1u&&!tcp_socket.reset;++attempt){
  const u32 start=service_uptime_ticks(),timeout=100u<<(attempt);
  u32 spins=0;while(service_uptime_ticks()-start<timeout&&spins++<2000000u&&tcp_socket.state==1u&&!tcp_socket.reset)network_poll();
  if(tcp_socket.state==4u){console_write_line("TCP: connection established.");return true;}
  if(tcp_socket.reset)break;
  if(attempt<2u)tcp_send_segment(0x02u,0,0,syn_sequence);
 }
 tcp_socket.state=0;console_write_line("TCP: connection failed after SYN retries.");return false;
}
bool tcp_send_text(const char* text){
 if(tcp_socket.state!=4u||!text)return false;u8 data[512];u32 length=0;while(text[length]&&length<sizeof(data)){data[length]=(u8)text[length];++length;}
 if(!length)return false;const u32 sequence=tcp_socket.send_next;tcp_socket.acked=false;
 tcp_socket.send_next+=length;
 for(u32 attempt=0;attempt<3u;++attempt){
  if(!tcp_send_segment(0x18u,data,length,sequence))return false;
  const u32 start=service_uptime_ticks(),timeout=100u<<(attempt);
  u32 spins=0;while(service_uptime_ticks()-start<timeout&&spins++<2000000u&&tcp_socket.last_ack<tcp_socket.send_next)network_poll();
  if(tcp_socket.last_ack>=tcp_socket.send_next){console_write_line("TCP: data acknowledged.");return true;}
 }
 console_write_line("TCP: data acknowledgement timed out after retransmissions.");return false;
}
void tcp_close(){
 if(tcp_socket.state==4u||tcp_socket.state==5u){tcp_send_segment(0x11u,0,0,tcp_socket.send_next);++tcp_socket.send_next;tcp_socket.state=6u;}
}

bool dns_skip_name(const u8* packet,u32 length,u32* offset){
 if(!packet||!offset||*offset>=length)return false;
 u32 position=*offset,resume=0,jumps=0;bool jumped=false;
 while(jumps++<32u){
  if(position>=length)return false;
  const u8 label=packet[position];
  if((label&0xC0u)==0xC0u){
   if(position+1u>=length)return false;
   const u32 target=((u32)(label&0x3Fu)<<8)|packet[position+1u];
   if(target>=length)return false;
   if(!jumped){resume=position+2u;jumped=true;}
   position=target;continue;
  }
  if(label&0xC0u)return false;
  ++position;
  if(!label){*offset=jumped?resume:position;return true;}
  if(label>63u||label>length-position)return false;
  position+=label;
 }
 return false;
}
bool dns_query(const char* hostname,u32* address){
 if(!hostname||!*hostname||!address||!network_ready()||!local_ip||!dns_server){
  console_write_line("DNS: configure IPv4 and DNS with DHCP first.");return false;
 }
 u8 packet[UDP_MAX_DATA];for(u32 i=0;i<sizeof(packet);++i)packet[i]=0;
 const u16 identifier=(u16)(service_uptime_ticks()^(local_ip>>8)^0x4B58u);
 write16(packet,identifier);write16(packet+2,0x0100u);write16(packet+4,1u);
 u32 offset=12u,label_start=0,label_length=0;
 for(u32 i=0;;++i){
  const char c=hostname[i];
  if(c=='.'||c==0){
   if(!label_length||label_length>63u||offset+label_length+2u>=sizeof(packet))return false;
   packet[offset++]=(u8)label_length;
   for(u32 j=0;j<label_length;++j){
    char ch=hostname[label_start+j];
    if(!((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='-'))return false;
    packet[offset++]=(u8)ch;
   }
   label_start=i+1u;label_length=0;
   if(c==0)break;
  }else{
   if(i>253u)return false;
   ++label_length;
  }
 }
 if(offset+5u>sizeof(packet))return false;
 packet[offset++]=0;write16(packet+offset,1u);offset+=2u;write16(packet+offset,1u);offset+=2u;
 const u16 source_port=(u16)(53000u+(service_uptime_ticks()%1000u));
 udp_received=false;
 if(!udp_send_raw(local_ip,dns_server,source_port,53u,packet,offset,false)){
  console_write_line("DNS: query transmission failed.");return false;
 }
 const u32 start=service_uptime_ticks();
 u32 spins=0;while(service_uptime_ticks()-start<500u&&spins++<4000000u&&!udp_received)network_poll();
 if(!udp_received||udp_source_ip!=dns_server||udp_source_port!=53u||udp_destination_port!=source_port){
  udp_received=false;console_write_line("DNS: query timed out.");return false;
 }
 const u32 response_length=udp_last_length;
 if(response_length<12u||read16(udp_last)!=identifier||(read16(udp_last+2)&0x8000u)==0u||
    (read16(udp_last+2)&0x000Fu)!=0u){
  udp_received=false;console_write_line("DNS: invalid response or name not found.");return false;
 }
 const u32 questions=read16(udp_last+4),answers=read16(udp_last+6);
 u32 cursor=12u;
 for(u32 i=0;i<questions;++i){
  if(!dns_skip_name(udp_last,response_length,&cursor)||cursor+4u>response_length){
   udp_received=false;console_write_line("DNS: malformed question section.");return false;
  }
  cursor+=4u;
 }
 for(u32 i=0;i<answers;++i){
  if(!dns_skip_name(udp_last,response_length,&cursor)||cursor+10u>response_length){
   udp_received=false;console_write_line("DNS: malformed answer section.");return false;
  }
  const u16 type=read16(udp_last+cursor),record_class=read16(udp_last+cursor+2u);
  const u16 data_length=read16(udp_last+cursor+8u);cursor+=10u;
  if(data_length>response_length-cursor){udp_received=false;console_write_line("DNS: truncated answer.");return false;}
  if(type==1u&&record_class==1u&&data_length==4u){
   *address=read32(udp_last+cursor);udp_received=false;return *address!=0u;
  }
  cursor+=data_length;
 }
 udp_received=false;console_write_line("DNS: no IPv4 A record found.");return false;
}

void show_udp(){
 if(!udp_received){console_write_line("UDP: no datagram received yet.");return;}
 console_write("UDP from ");print_ip(udp_source_ip);console_write(":");print_number(udp_source_port);console_write(" (");print_number(udp_last_length);console_write_line(" bytes)");
 print_text(udp_last,udp_last_length);console_write_line("");udp_received=false;
}
}
namespace {
bool block_driver_start(){return block_init();}
bool block_driver_stop(){return block_shutdown();}
bool ethernet_driver_start(){
 for(u32 i=0;i<ARP_CACHE_SIZE;++i)arp_cache[i]={};
 local_ip=netmask=gateway=dns_server=0;
 ping_waiting=ping_received=dhcp_offer=dhcp_ack=false;
 tcp_socket={};udp_received=false;udp_last_length=0;
 return ethernet_init();
}
bool ethernet_driver_stop(){
 if(!ethernet_shutdown())return false;
 for(u32 i=0;i<ARP_CACHE_SIZE;++i)arp_cache[i]={};
 local_ip=netmask=gateway=dns_server=0;
 ping_waiting=ping_received=dhcp_offer=dhcp_ack=false;
 tcp_socket={};udp_received=false;udp_last_length=0;
 return true;
}
}
bool network_init(){
 pci_init();driver_manager_init();for(u32 i=0;i<ARP_CACHE_SIZE;++i)arp_cache[i]={};
 local_ip=netmask=gateway=dns_server=0;ping_waiting=ping_received=dhcp_offer=dhcp_ack=false;tcp_socket={};
 console_write("PCI: ");print_number(pci_device_count());console_write_line(" devices enumerated.");
 driver_register_ex("ATA/USB block storage","storage",0,block_driver_start,block_driver_stop);
 driver_register_ex("Ethernet network adapter","network",0,ethernet_driver_start,ethernet_driver_stop);driver_start_all();
 if(block_sector_count()){console_write("Storage driver: ");console_write_line(block_device_name());}
 if(ethernet_ready()){console_write("Ethernet adapter: ");console_write_line(ethernet_name());console_write_line("Network stack: Ethernet, ARP, IPv4, ICMP, UDP and TCP ready.");}
 else console_write_line("Network stack: no supported Ethernet adapter.");
 return ethernet_ready();
}
bool network_ready(){return ethernet_ready();}
void network_poll(){ethernet_poll();}
void network_receive_frame(const u8* frame,u32 length){
 if(!frame||length<14u)return;const u16 type=read16(frame+12);
 if(type==0x0806u&&length>=42u){
  const u8* a=frame+14;if(read16(a)!=1u||read16(a+2)!=0x0800u||a[4]!=6u||a[5]!=4u)return;
  const u16 operation=read16(a+6);const u32 sender_ip=read32(a+14),target_ip=read32(a+24);
  const u8* sender_mac=a+8;if(sender_ip)cache_arp(sender_ip,sender_mac);
  if(operation==1u&&local_ip&&target_ip==local_ip)send_arp(sender_ip,true,sender_mac);return;
 }
 if(type!=0x0800u||length<34u)return;const u8* ip=frame+14;const u32 ihl=(u32)(ip[0]&15u)*4u;const u32 total=read16(ip+2);
 if((ip[0]>>4)!=4u||ihl<20u||total<ihl||total>length-14u||checksum(ip,ihl)!=0)return;
 const u32 source=read32(ip+12),destination=read32(ip+16);const u8 protocol=ip[9];
 const bool dhcp_candidate=protocol==17u&&total>=ihl+8u&&read16(ip+ihl+2u)==DHCP_CLIENT_PORT;
 if(destination!=local_ip&&!(dhcp_candidate&&local_ip==0)&&!(protocol==17u&&destination==0xFFFFFFFFu&&total>=8u))return;
 if(protocol==17u){udp_input(source,destination,ip+ihl,total-ihl);return;}
 if(protocol==6u){tcp_input(source,destination,ip+ihl,total-ihl);return;}
 if(protocol!=1u||total<ihl+8u||(read16(ip+6)&0x1FFFu))return;
 const u8* icmp=ip+ihl;const u32 icmp_len=total-ihl;if(checksum(icmp,icmp_len)!=0)return;
 if(icmp[0]==0u&&icmp_len>=8u&&ping_waiting&&source==ping_target&&read16(icmp+4)==ICMP_ID&&read16(icmp+6)==ping_sequence)ping_received=true;
 if(icmp[0]==8u&&icmp_len<=MAX_FRAME-14u-ihl){
  u8 out[MAX_FRAME];copy_mac(out,frame+6);copy_mac(out+6,ethernet_mac());write16(out+12,0x0800u);
  u8* out_ip=out+14;for(u32 i=0;i<ihl;++i)out_ip[i]=ip[i];
  write32(out_ip+12,local_ip);write32(out_ip+16,source);out_ip[8]=64;write16(out_ip+10,0);write16(out_ip+10,checksum(out_ip,ihl));
  u8* out_icmp=out_ip+ihl;for(u32 i=0;i<icmp_len;++i)out_icmp[i]=icmp[i];out_icmp[0]=0;write16(out_icmp+2,0);write16(out_icmp+2,checksum(out_icmp,icmp_len));send_frame(out,14u+total);
 }
}
void network_command(char* arguments){
 if(!arguments)arguments=(char*)"";
 char* p=arguments;char* action=token(p);
 if(!*action||equals(action,"info")){show_network();return;}
 if(equals(action,"drivers")){driver_list();return;}
 if(equals(action,"poll")){network_poll();console_write_line("Network receive queue polled.");return;}
 if(equals(action,"config")){
  char* a=token(p);char* b=token(p);char* c=token(p);u32 ip=0,mask=0,gw=0;
  if(!parse_ip(a,&ip)||!parse_ip(b,&mask)||!parse_ip(c,&gw)||!ip||!mask){console_write_line("Usage: net config IP MASK GATEWAY");return;}
  local_ip=ip;netmask=mask;gateway=gw;console_write_line("IPv4 configuration applied (RAM only).");return;
 }
 if(equals(action,"dhcp")){dhcp_client();return;}
 if(equals(action,"dns")){
  const char* hostname=token(p);u32 address=0;
  if(!hostname||!*hostname){console_write_line("Usage: net dns HOSTNAME");return;}
  if(dns_query(hostname,&address)){
   console_write("DNS: ");console_write(hostname);console_write(" -> ");print_ip(address);console_write_line("");
  }
  return;
 }
 if(equals(action,"ping")){u32 ip=0;if(!parse_ip(token(p),&ip)){console_write_line("Usage: net ping IP");return;}ping(ip);return;}
 if(equals(action,"udp")){
  char* ip_text=token(p);char* port_text=token(p);char* payload=token(p);u32 ip=0;u16 port=0;
  if(!parse_ip(ip_text,&ip)||!parse_port(port_text,&port)||!payload||!*payload){console_write_line("Usage: net udp IP PORT TEXT");return;}
  u32 n=0;while(payload[n]&&n<UDP_MAX_DATA)++n;
  if(udp_send(ip,49152u,port,(const u8*)payload,n))console_write_line("UDP: datagram transmitted.");else console_write_line("UDP: transmit failed.");return;
 }
 if(equals(action,"udp-recv")){show_udp();return;}
 if(equals(action,"tcp")){
  char* sub=token(p);
  if(equals(sub,"connect")){
   u32 ip=0;u16 port=0;if(!parse_ip(token(p),&ip)||!parse_port(token(p),&port)){console_write_line("Usage: net tcp connect IP PORT");return;}tcp_connect(ip,port);return;
  }
  if(equals(sub,"send")){char* payload=token(p);if(!payload||!*payload)console_write_line("Usage: net tcp send TEXT");else tcp_send_text(payload);return;}
  if(equals(sub,"recv")){if(!tcp_socket.rx_length)console_write_line("TCP: receive buffer empty.");else{console_write("TCP: ");print_text(tcp_socket.rx,tcp_socket.rx_length);console_write_line("");tcp_socket.rx_length=0;}return;}
  if(equals(sub,"close")){tcp_close();return;}
  console_write_line("Usage: net tcp connect IP PORT | send TEXT | recv | close");return;
 }
 console_write_line("Usage: net info | dhcp | dns HOSTNAME | config IP MASK GATEWAY | ping IP | udp IP PORT TEXT | udp-recv | tcp ...");
}
