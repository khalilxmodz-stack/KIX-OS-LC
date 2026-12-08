#include "ac97.hpp"
#include "pci.hpp"
#include "console.hpp"
#include "service.hpp"

namespace {
const u32 DMA_BYTES=32768u;
const u32 AC97_CODEC_READY=1u<<8;
const u16 PO_BDBAR=0x10u,PO_LVI=0x15u,PO_SR=0x16u,PO_CR=0x1Bu;
const u16 GLOB_CNT=0x2Cu,GLOB_STA=0x30u;
const u16 CODEC_MASTER=0x02u,CODEC_PCM_OUT=0x18u;
const u16 CODEC_EXT_ID=0x28u,CODEC_EXT_STATUS=0x2Au,CODEC_PCM_RATE=0x2Cu;
struct __attribute__((packed,aligned(16))) BufferDescriptor {
 u32 address;
 u16 samples;
 u16 control;
};
BufferDescriptor descriptor __attribute__((aligned(16)));
u8 dma_buffer[DMA_BYTES] __attribute__((aligned(4096)));
u16 mixer_base=0,busmaster_base=0;
bool initialized=false,variable_rate=false,active=false;
u32 active_owner=0;
inline void outb(u16 port,u8 value){asm volatile("outb %0,%1"::"a"(value),"Nd"(port):"memory");}
inline void outw(u16 port,u16 value){asm volatile("outw %0,%1"::"a"(value),"Nd"(port):"memory");}
inline void outl(u16 port,u32 value){asm volatile("outl %0,%1"::"a"(value),"Nd"(port):"memory");}
inline u8 inb(u16 port){u8 v;asm volatile("inb %1,%0":"=a"(v):"Nd"(port):"memory");return v;}
inline u16 inw(u16 port){u16 v;asm volatile("inw %1,%0":"=a"(v):"Nd"(port):"memory");return v;}
inline u32 inl(u16 port){u32 v;asm volatile("inl %1,%0":"=a"(v):"Nd"(port):"memory");return v;}
void reset_output_channel(){
 if(!busmaster_base)return;
 outb((u16)(busmaster_base+PO_CR),0x02u);
 for(u32 i=0;i<1000u;++i)asm volatile("pause");
 outb((u16)(busmaster_base+PO_CR),0u);
 outw((u16)(busmaster_base+PO_SR),0x1Cu);
}
bool set_sample_rate(u32 rate){
 if(rate<8000u||rate>48000u)return false;
 if(rate!=48000u&&!variable_rate)return false;
 if(variable_rate){
  outw((u16)(mixer_base+CODEC_PCM_RATE),(u16)rate);
  for(u32 i=0;i<10000u;++i){
   if(inw((u16)(mixer_base+CODEC_PCM_RATE))==(u16)rate)return true;
   asm volatile("pause");
  }
  return false;
 }
 return true;
}
}

void ac97_init(){
 initialized=false;active=false;active_owner=0;mixer_base=0;busmaster_base=0;variable_rate=false;
 PciDevice device={};
 if(!pci_find_class(0x04u,0x01u,&device)){
  console_write_line("AC97: no PCI audio controller; PCM playback unavailable.");
  return;
 }
 const u32 nambar=device.bars[0],nabmbar=device.bars[1];
 if(!(nambar&1u)||!(nabmbar&1u)){
  console_write_line("AC97: controller BARs are not I/O ports.");
  return;
 }
 mixer_base=(u16)(nambar&0xFFFCu);busmaster_base=(u16)(nabmbar&0xFFFCu);
 if(!mixer_base||!busmaster_base||mixer_base>0xFEC0u||busmaster_base>0xFEC0u){
  console_write_line("AC97: invalid I/O BAR range.");
  mixer_base=busmaster_base=0;return;
 }
 const u32 command=pci_config_read32(&device,0x04u);
 pci_config_write16(&device,0x04u,(u16)(command|0x0005u));
 /* Deassert AC'97 cold reset, then wait for the primary codec-ready indication. */
 outl((u16)(busmaster_base+GLOB_CNT),0x00000002u);
 const u32 start=service_uptime_ticks();
 while((u32)(service_uptime_ticks()-start)<100u){
  if(inl((u16)(busmaster_base+GLOB_STA))&AC97_CODEC_READY)break;
  asm volatile("pause");
 }
 if(!(inl((u16)(busmaster_base+GLOB_STA))&AC97_CODEC_READY)){
  console_write_line("AC97: controller found, but codec did not become ready.");
  mixer_base=busmaster_base=0;return;
 }
 /* Enable variable-rate audio when the codec advertises it; otherwise use 48 kHz. */
 const u16 ext_id=inw((u16)(mixer_base+CODEC_EXT_ID));
 variable_rate=(ext_id&1u)!=0u;
 if(variable_rate)outw((u16)(mixer_base+CODEC_EXT_STATUS),(u16)(inw((u16)(mixer_base+CODEC_EXT_STATUS))|1u));
 outw((u16)(mixer_base+CODEC_MASTER),0x0000u);
 outw((u16)(mixer_base+CODEC_PCM_OUT),0x0000u);
 reset_output_channel();
 descriptor.address=(u32)dma_buffer;
 descriptor.samples=(u16)(DMA_BYTES/2u);
 descriptor.control=0x8000u;
 outl((u16)(busmaster_base+PO_BDBAR),(u32)&descriptor);
 initialized=true;
 console_write_line(variable_rate?
  "AC97: PCM output ready; variable sample rates enabled.":
  "AC97: PCM output ready; fixed 48 kHz mode.");
}
bool ac97_ready(){return initialized;}
bool ac97_play_pcm(u32 owner,const u8* samples,u32 byte_count,u32 sample_rate,u32 channels){
 if(!initialized||!owner||!samples||!byte_count||byte_count>DMA_BYTES||
    channels!=2u||(byte_count&3u)||!set_sample_rate(sample_rate)||active)return false;
 active=true;active_owner=owner;
 for(u32 i=0;i<byte_count;++i)dma_buffer[i]=samples[i];
 descriptor.address=(u32)dma_buffer;
 descriptor.samples=(u16)(byte_count/2u);
 descriptor.control=0x8000u; /* Interrupt on completion. */
 outb((u16)(busmaster_base+PO_CR),0x02u);
 for(u32 i=0;i<1000u;++i)asm volatile("pause");
 outb((u16)(busmaster_base+PO_CR),0u);
 outl((u16)(busmaster_base+PO_BDBAR),(u32)&descriptor);
 outw((u16)(busmaster_base+PO_SR),0x1Cu);
 outb((u16)(busmaster_base+PO_LVI),0u);
 outb((u16)(busmaster_base+PO_CR),0x01u);
 const u32 frames=byte_count/4u;
 const u32 duration=(frames*100u)/sample_rate+50u;
 const u32 start=service_uptime_ticks();
 u32 saved_flags=0;
 bool completed=false;
 /* Syscalls enter through an interrupt gate with IF cleared. Re-enable interrupts
    while waiting so the PIT advances the deadline, then restore the caller's IF. */
 asm volatile("pushfl; popl %0":"=r"(saved_flags)::"memory");
 asm volatile("sti":::"memory");
 while((u32)(service_uptime_ticks()-start)<duration){
  const u16 status=inw((u16)(busmaster_base+PO_SR));
  if(status&0x10u)break; /* FIFO error. */
  if(status&0x08u){completed=true;break;} /* BCIS: the IOC descriptor completed. */
  asm volatile("pause");
 }
 asm volatile("cli":::"memory");
 outb((u16)(busmaster_base+PO_CR),0u);
 outw((u16)(busmaster_base+PO_SR),0x1Cu);
 if(saved_flags&0x200u)asm volatile("sti":::"memory");
 active=false;active_owner=0;
 return completed;
}
void ac97_stop(u32 owner){
 if(!owner||!active||active_owner!=owner)return;
 outb((u16)(busmaster_base+PO_CR),0u);
 outw((u16)(busmaster_base+PO_SR),0x1Cu);
 active=false;active_owner=0;
}
