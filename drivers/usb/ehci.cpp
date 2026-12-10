#include "block.hpp"
#include "console.hpp"
#include "memory.hpp"
#include "paging.hpp"
#include "pci.hpp"
#include "service.hpp"
#include "types.hpp"
#include "usb_hid.hpp"
#include "driver.hpp"

namespace {
const u32 EHCI_CAP_LENGTH=0x00u;
const u32 EHCI_HCSPARAMS=0x04u;
const u32 EHCI_HCCPARAMS=0x08u;
const u32 EHCI_USBCMD=0x00u;
const u32 EHCI_USBSTS=0x04u;
const u32 EHCI_USBINTR=0x08u;
const u32 EHCI_FRINDEX=0x0Cu;
const u32 EHCI_CTRLDSSEGMENT=0x10u;
const u32 EHCI_ASYNCLISTADDR=0x18u;
const u32 EHCI_CONFIGFLAG=0x40u;
const u32 EHCI_PORTSC=0x44u;
const u32 CMD_RUN=1u<<0;
const u32 CMD_RESET=1u<<1;
const u32 CMD_PERIODIC_ENABLE=1u<<4;
const u32 CMD_ASYNC_ENABLE=1u<<5;
const u32 STS_HALTED=1u<<12;
const u32 STS_PERIODIC=1u<<14;
const u32 STS_ASYNC=1u<<15;
const u32 PORT_CONNECT=1u<<0;
const u32 PORT_ENABLE=1u<<2;
const u32 PORT_RESET=1u<<8;
const u32 PORT_POWER=1u<<12;
const u32 PORT_OWNER=1u<<13;
const u32 PORT_CHANGE=(1u<<1)|(1u<<3)|(1u<<5);
const u32 MAX_DEVICES=16u;
const u32 MAX_HID_ENDPOINTS=8u;
const u32 MAX_DESCRIPTOR=512u;
const u32 USB_TIMEOUT_SPINS=250000000u;
const u32 USB_TIMEOUT_TICKS=100u;
const u32 CBW_SIGNATURE=0x43425355u;
const u32 CSW_SIGNATURE=0x53425355u;

enum UsbSpeed { USB_FULL=0, USB_LOW=1, USB_HIGH=2 };

struct __attribute__((packed)) SetupPacket {
    u8 request_type, request;
    u16 value, index, length;
};
struct __attribute__((packed)) CommandBlockWrapper {
    u32 signature, tag, transfer_length;
    u8 flags, lun, command_length, command[16];
};
struct __attribute__((aligned(32))) QueueTransferDescriptor {
    u32 next, alternate;
    volatile u32 token;
    u32 buffer[5];
};
struct __attribute__((aligned(32))) QueueHead {
    volatile u32 horizontal, endpoint_characteristics, endpoint_capabilities;
    volatile u32 current, next, alternate, token;
    volatile u32 buffer[5];
};
struct UsbDevice {
    u8 address, speed, max_packet_zero, tt_hub, tt_port;
    u8 bulk_in, bulk_out;
    u16 bulk_in_packet, bulk_out_packet;
    u8 toggle_in, toggle_out;
    bool is_hub, is_storage;
    u8 configuration, hub_ports;
    bool is_hid;
    u8 hid_interface,hid_protocol,hid_endpoint,hid_interval;
    u16 hid_packet;
    u16 vendor, product;
    u32 sectors;
};

volatile u32* registers=0;
u32 operational=0, port_count=0,mapped_controller_base=0;
PciDevice controller_device={};bool controller_device_valid=false,quiescing=false;
QueueHead async_queue __attribute__((aligned(32)));
QueueHead transfer_queue __attribute__((aligned(32)));
QueueTransferDescriptor transfer_descriptors[3] __attribute__((aligned(32)));
SetupPacket setup_packet __attribute__((aligned(16)));
u8 descriptor[MAX_DESCRIPTOR] __attribute__((aligned(4096)));
u8 hub_descriptor[16] __attribute__((aligned(16)));
u8 port_status[4] __attribute__((aligned(16)));
u8 capacity_data[8] __attribute__((aligned(16)));
u8 csw_data[16] __attribute__((aligned(16)));
u8 cbw_data[32] __attribute__((aligned(16)));
u8 sector_bounce[512] __attribute__((aligned(4096)));
UsbDevice devices[MAX_DEVICES];
struct __attribute__((aligned(32))) EhciHidSlot {
    QueueHead qh;
    QueueTransferDescriptor qtd;
    u8 report[64];
    int hid_id;
    u8 address,endpoint,protocol,toggle;
    u16 packet;
    bool active;
};
alignas(4096) u32 periodic_frame_list[1024];
EhciHidSlot hid_slots[MAX_HID_ENDPOINTS] __attribute__((aligned(32)));
u32 hid_count=0;
u32 device_count=0, next_address=1, storage_index=0xFFFFFFFFu, command_tag=1;
u32 storage_sectors=0;
bool controller_ready=false, storage_ready=false, periodic_ready=false;
struct HubRecord {bool active;u32 device_index;u8 ports;u16 connected_mask;};
HubRecord hubs[MAX_DEVICES];u32 hub_count=0;
u8 root_connect_mask=0;u32 last_hotplug_tick=0;bool hotplug_rescanning=false;

inline u32 mmio_read(u32 address) {
    return *(volatile u32*)address;
}
inline void mmio_write(u32 address,u32 value) {
    *(volatile u32*)address=value;
}
inline void pause_cpu() { asm volatile("pause"); }
void clear_memory(void* ptr,u32 size) {
    u8* p=(u8*)ptr;for(u32 i=0;i<size;++i)p[i]=0;
}
void log_hex(const char* label,u32 value) {
    static const char digits[]="0123456789ABCDEF";
    char out[11]={'0','x','0','0','0','0','0','0','0','0',0};
    for(u32 i=0;i<8u;++i)out[2u+i]=digits[(value>>(28u-i*4u))&15u];
    console_write(label);console_write(out);console_write_line("");
}
void log_port(u32 port,u32 status) {
    char number[4]={'0','0','0',0};u32 n=port+1u;
    number[2]=(char)('0'+(n%10u));n/=10u;
    number[1]=(char)('0'+(n%10u));n/=10u;
    number[0]=(char)('0'+(n%10u));
    console_write("USB EHCI: root port ");console_write(number);console_write(" PORTSC=");
    log_hex("",status);
}
u16 get16(const u8* p) { return (u16)p[0]|((u16)p[1]<<8); }
u32 get32(const u8* p) {
    return (u32)p[0]|((u32)p[1]<<8)|((u32)p[2]<<16)|((u32)p[3]<<24);
}
u32 get_be32(const u8* p) {
    return ((u32)p[0]<<24)|((u32)p[1]<<16)|((u32)p[2]<<8)|(u32)p[3];
}
u32 physical(const void* p) { return (u32)p; }

bool wait_ms(u32 milliseconds) {
    if(!milliseconds)return true;
    // PIT runs at 100 Hz in KIX OS. Use its monotonic tick count for reset
    // and power-good delays; some emulators do not advance EHCI FRINDEX
    // reliably while the controller is in a port-reset transition.
    const u32 required_ticks=(milliseconds+9u)/10u;
    const u32 start=service_uptime_ticks();
    const u32 spin_limit=milliseconds*1000000u+5000000u;
    for(u32 spin=0;spin<spin_limit;++spin) {
        if((u32)(service_uptime_ticks()-start)>=required_ticks)return true;
        if(!(spin&0x3FFu))pause_cpu();
    }
    console_write_line("USB EHCI: PIT delay timed out.");
    return false;
}

bool take_bios_ownership(const PciDevice& pci,u32 hccparams) {
    u32 capability=(hccparams>>8)&0xFFu;
    for(u32 guard=0;capability&&guard<32u;++guard) {
        const u32 header=pci_config_read32(&pci,(u8)capability);
        const u8 id=(u8)header;
        if(id==1u) {
            const u16 ownership=(u16)(header>>16);
            pci_config_write16(&pci,(u8)(capability+2u),(u16)(ownership|0x0100u));
            bool released=false;
            for(u32 spin=0;spin<2000000u;++spin) {
                if(!(pci_config_read32(&pci,(u8)capability)&(1u<<16))) {
                    released=true;break;
                }
                if(!(spin&0x3FFu))pause_cpu();
            }
            if(!released) {
                console_write_line("USB EHCI: firmware did not release controller ownership.");
                return false;
            }
            pci_config_write16(&pci,(u8)(capability+4u),0u);
            return true;
        }
        capability=(header>>8)&0xFFu;
    }
    return true;
}

bool find_controller(u32* bar_out,u32* hcs_out,u32* hcc_out) {
    if(mapped_controller_base)return false;
    for(u32 i=0;i<pci_device_count();++i) {
        PciDevice pci;
        if(!pci_device_at(i,&pci))continue;
        if(pci.class_code!=0x0Cu||pci.subclass!=0x03u||pci.programming_interface!=0x20u)continue;
        const u32 bar=pci.bars[0];
        if(!bar||(bar&1u)||((bar>>1)&3u)==2u)continue;
        const u32 physical_bar=bar&0xFFFFFFF0u;
        if(!physical_bar)continue;
        u32 virtual_bar=0;
        if(!driver_resource_map_mmio(physical_bar,0x1000u,&virtual_bar)) {
            console_write_line("USB EHCI: could not map controller MMIO.");
            continue;
        }
        mapped_controller_base=virtual_bar;controller_device=pci;controller_device_valid=true;
        const u32 command=pci_config_read32(&pci,0x04u);
        pci_config_write16(&pci,0x04u,(u16)(command|0x0006u));
        registers=(volatile u32*)virtual_bar;
        const u32 cap_length=*(volatile u8*)((u8*)registers+EHCI_CAP_LENGTH);
        if(cap_length<0x10u||cap_length>0x40u){
            const u16 enabled=(u16)pci_config_read32(&pci,0x04u);
            pci_config_write16(&pci,0x04u,(u16)(enabled&~0x0006u));
            if(!driver_resource_unmap_mmio(virtual_bar,0x1000u))return false;
            mapped_controller_base=0;controller_device_valid=false;registers=0;continue;
        }
        operational=virtual_bar+cap_length;
        const u32 hcs=mmio_read(virtual_bar+EHCI_HCSPARAMS);
        const u32 hcc=mmio_read(virtual_bar+EHCI_HCCPARAMS);
        if(!take_bios_ownership(pci,hcc)){
            const u16 enabled=(u16)pci_config_read32(&pci,0x04u);
            pci_config_write16(&pci,0x04u,(u16)(enabled&~0x0006u));
            if(!driver_resource_unmap_mmio(virtual_bar,0x1000u))return false;
            mapped_controller_base=0;controller_device_valid=false;registers=0;operational=0;continue;
        }
        *bar_out=physical_bar;*hcs_out=hcs;*hcc_out=hcc;
        return true;
    }
    return false;
}

bool start_controller(u32 hcsparams) {
    u32 command=mmio_read(operational+EHCI_USBCMD);
    mmio_write(operational+EHCI_USBCMD,command&~CMD_RUN);
    bool halted=false;
    for(u32 spin=0;spin<2000000u;++spin) {
        if(mmio_read(operational+EHCI_USBSTS)&STS_HALTED) { halted=true;break; }
        if(!(spin&0x3FFu))pause_cpu();
    }
    if(!halted)return false;
    mmio_write(operational+EHCI_USBCMD,CMD_RESET);
    bool reset=false;
    for(u32 spin=0;spin<2000000u;++spin) {
        if(!(mmio_read(operational+EHCI_USBCMD)&CMD_RESET)) { reset=true;break; }
        if(!(spin&0x3FFu))pause_cpu();
    }
    if(!reset)return false;
    mmio_write(operational+EHCI_USBINTR,0u);
    mmio_write(operational+EHCI_USBSTS,0x3Fu);
    mmio_write(operational+EHCI_CTRLDSSEGMENT,0u);
    mmio_write(operational+0x14u,0u);
    clear_memory(&async_queue,sizeof(async_queue));
    clear_memory(&transfer_queue,sizeof(transfer_queue));
    // Keep a dedicated, self-linked reclamation head. Active transfers are
    // inserted immediately after this sentinel and never carry the H bit.
    async_queue.horizontal=physical(&async_queue)|0x02u;
    async_queue.endpoint_characteristics=1u<<15;
    async_queue.endpoint_capabilities=0u;
    async_queue.current=0u;
    async_queue.next=1u;
    async_queue.alternate=1u;
    async_queue.token=0u;
    transfer_queue.horizontal=physical(&async_queue)|0x02u;
    transfer_queue.next=1u;
    transfer_queue.alternate=1u;
    for(u32 i=0;i<1024u;++i)periodic_frame_list[i]=1u;
    mmio_write(operational+0x14u,physical(periodic_frame_list));
    mmio_write(operational+EHCI_ASYNCLISTADDR,physical(&async_queue));
    log_hex("USB EHCI: asynchronous list address=",mmio_read(operational+EHCI_ASYNCLISTADDR));
    log_hex("USB EHCI: reclamation head address=",physical(&async_queue));
    mmio_write(operational+EHCI_CONFIGFLAG,1u);
    controller_ready=true;
    mmio_write(operational+EHCI_USBCMD,CMD_RUN);
    bool running=false;
    for(u32 spin=0;spin<2000000u;++spin) {
        const u32 status=mmio_read(operational+EHCI_USBSTS);
        if(!(status&STS_HALTED)) { running=true;break; }
        if(!(spin&0x3FFu))pause_cpu();
    }
    if(!running) { controller_ready=false;return false; }
    port_count=hcsparams&0x0Fu;
    log_hex("USB EHCI: HCSPARAMS=",hcsparams);
    log_hex("USB EHCI: HCCPARAMS=",*(volatile u32*)((u32)registers+EHCI_HCCPARAMS));
    if(!port_count||port_count>15u) { controller_ready=false;return false; }
    log_hex("USB EHCI: root port count=",port_count);
    if(hcsparams&(1u<<4)) {
        for(u32 p=0;p<port_count;++p) {
            const u32 offset=EHCI_PORTSC+p*4u;
            u32 value=mmio_read(operational+offset);
            value&=~(PORT_RESET|PORT_OWNER|PORT_CHANGE);
            value|=PORT_POWER;
            mmio_write(operational+offset,value);
        }
    }
    log_hex("USB EHCI: FRINDEX after start=",mmio_read(operational+EHCI_FRINDEX));
    if(!wait_ms(100u))console_write_line("USB EHCI: FRINDEX did not advance through startup settle delay.");
    return true;
}

u32 endpoint_characteristics(const UsbDevice& device,u8 endpoint,u16 packet,bool control) {
    u32 speed=device.speed==USB_HIGH?2u:(device.speed==USB_LOW?1u:0u);
    u32 value=(u32)(device.address&0x7Fu)|((u32)(endpoint&15u)<<8)|(speed<<12);
    if(control)value|=1u<<14;
    value|=((u32)packet&0x7FFu)<<16;
    // QH_HEAD is reserved for the asynchronous reclamation sentinel only.
    // Ordinary transfer queue heads must never set bit 15.
    // The C bit is only set for full-/low-speed control endpoints behind a
    // transaction translator; setting it on a high-speed control QH is invalid.
    if(control&&device.speed!=USB_HIGH)value|=1u<<27;
    value|=4u<<28;
    return value;
}
u32 endpoint_capabilities(const UsbDevice& device) {
    if(device.speed==USB_HIGH)return 1u<<30;
    if(!device.tt_hub||!device.tt_port)return 0u;
    return 0x01u|(0x1Cu<<8)|((u32)(device.tt_hub&0x7Fu)<<16)|
           ((u32)(device.tt_port&0x7Fu)<<23)|(1u<<30);
}
bool fill_qtd(QueueTransferDescriptor& qtd,u8 pid,void* buffer,u32 length,u8 toggle,bool ioc) {
    clear_memory(&qtd,sizeof(qtd));
    qtd.next=1u;qtd.alternate=1u;
    if(length>0x7FFFu)return false;
    if(length) {
        const u32 address=physical(buffer);
        const u32 first=address&0xFFFFF000u;
        const u32 last=(address+length-1u)&0xFFFFF000u;
        if((last-first)/4096u>4u)return false;
        for(u32 i=0;i<5u;++i) {
            const u32 page=first+i*4096u;
            qtd.buffer[i]=(i<=(last-first)/4096u)?page:0u;
        }
        qtd.buffer[0]=address;
    }
    qtd.token=(1u<<7)|(3u<<10)|((u32)(pid&3u)<<8)|
              ((length&0x7FFFu)<<16)|((u32)(toggle&1u)<<31)|(ioc?1u<<15:0u);
    return true;
}
bool set_async_schedule(bool enabled) {
    u32 command=mmio_read(operational+EHCI_USBCMD);
    if(enabled)command|=CMD_ASYNC_ENABLE;
    else command&=~CMD_ASYNC_ENABLE;
    mmio_write(operational+EHCI_USBCMD,command);
    for(u32 spin=0;spin<2000000u;++spin) {
        const bool active=(mmio_read(operational+EHCI_USBSTS)&STS_ASYNC)!=0;
        if(active==enabled)return true;
        if(!(spin&0x3FFu))pause_cpu();
    }
    return false;
}
bool run_queue(u32 count) {
    if(!controller_ready||!count||count>3u)return false;
    // Stop the asynchronous engine before changing DMA-visible schedule state.
    if(!set_async_schedule(false)) {
        console_write_line("USB EHCI: async schedule did not stop before transfer.");
        log_hex("USB EHCI: USBSTS=",mmio_read(operational+EHCI_USBSTS));
        return false;
    }
    transfer_queue.current=0u;
    transfer_queue.next=physical(&transfer_descriptors[0]);
    transfer_queue.alternate=1u;
    transfer_queue.horizontal=physical(&async_queue)|0x02u;
    // Publish the active transfer QH after the reclamation sentinel.
    asm volatile("":::"memory");
    async_queue.horizontal=physical(&transfer_queue)|0x02u;
    asm volatile("":::"memory");
    bool complete=false;
    if(!set_async_schedule(true)) {
        async_queue.horizontal=physical(&async_queue)|0x02u;
        console_write_line("USB EHCI: async schedule did not start.");
        log_hex("USB EHCI: USBSTS=",mmio_read(operational+EHCI_USBSTS));
        return false;
    }
    const u32 transfer_started=service_uptime_ticks();
    u32 active_status=0,active_command=0,active_current=0,active_next=0,active_qh_token=0;
    for(u32 spin=0;spin<USB_TIMEOUT_SPINS;++spin) {
        active_status=mmio_read(operational+EHCI_USBSTS);
        active_command=mmio_read(operational+EHCI_USBCMD);
        active_current=transfer_queue.current;
        active_next=transfer_queue.next;
        active_qh_token=transfer_queue.token;
        if(!(transfer_descriptors[count-1u].token&(1u<<7))) { complete=true;break; }
        if(transfer_queue.token&0x7Cu)break;
        // Give the controller model/hardware enough real time to service the
        // asynchronous schedule; a tight polling loop can starve emulators.
        if((u32)(service_uptime_ticks()-transfer_started)>=USB_TIMEOUT_TICKS)break;
        if(!(spin&0x3FFu))pause_cpu();
    }
    const u32 qh_token=transfer_queue.token;
    const u32 last_token=transfer_descriptors[count-1u].token;
    const bool stopped=set_async_schedule(false);
    asm volatile("":::"memory");
    async_queue.horizontal=physical(&async_queue)|0x02u;
    transfer_queue.next=1u;
    if(!stopped)console_write_line("USB EHCI: async schedule failed to stop after transfer.");
    if(!complete) {
        console_write_line("USB EHCI: qTD remained active or transfer halted.");
        log_hex("USB EHCI: ASYNCLISTADDR=",mmio_read(operational+EHCI_ASYNCLISTADDR));
        log_hex("USB EHCI: active USBSTS=",active_status);
        log_hex("USB EHCI: active USBCMD=",active_command);
        log_hex("USB EHCI: active QH current=",active_current);
        log_hex("USB EHCI: active QH next=",active_next);
        log_hex("USB EHCI: active QH token=",active_qh_token);
        log_hex("USB EHCI: QH current=",transfer_queue.current);
        log_hex("USB EHCI: QH next=",transfer_queue.next);
        log_hex("USB EHCI: QH token=",qh_token);
        log_hex("USB EHCI: transfer elapsed PIT ticks=",(u32)(service_uptime_ticks()-transfer_started));
        log_hex("USB EHCI: setup qTD token=",transfer_descriptors[0].token);
        log_hex("USB EHCI: data qTD token=",transfer_descriptors[1].token);
        log_hex("USB EHCI: final qTD token=",last_token);
        log_hex("USB EHCI: async head link=",async_queue.horizontal);
        log_hex("USB EHCI: USBSTS=",mmio_read(operational+EHCI_USBSTS));
        log_hex("USB EHCI: USBCMD=",mmio_read(operational+EHCI_USBCMD));
        return false;
    }
    if((last_token&0x7Cu)||(qh_token&0x7Cu)) {
        console_write_line("USB EHCI: qTD completed with an error.");
        log_hex("USB EHCI: QH token=",qh_token);
        log_hex("USB EHCI: final qTD token=",last_token);
        return false;
    }
    return stopped;
}

bool control_transfer(const UsbDevice& device,const SetupPacket& setup,void* data,u32 length,bool input,u32* actual_out) {
    if(length>MAX_DESCRIPTOR||setup.length!=length||!device.max_packet_zero)return false;
    setup_packet=setup;
    const u8 data_pid=input?1u:0u;
    const u32 setup_phys=physical(&setup_packet);
    if(!fill_qtd(transfer_descriptors[0],2u,(void*)setup_phys,8u,0u,false))return false;
    u32 count=0;
    if(length) {
        if(!fill_qtd(transfer_descriptors[1],data_pid,data,length,1u,false))return false;
        if(!fill_qtd(transfer_descriptors[2],input?0u:1u,0,0u,1u,true))return false;
        transfer_descriptors[0].next=physical(&transfer_descriptors[1]);
        transfer_descriptors[1].next=physical(&transfer_descriptors[2]);
        transfer_descriptors[1].alternate=physical(&transfer_descriptors[2]);
        count=3u;
    } else {
        // USB control requests without a data stage still finish with an IN status qTD.
        if(!fill_qtd(transfer_descriptors[1],1u,0,0u,1u,true))return false;
        transfer_descriptors[0].next=physical(&transfer_descriptors[1]);
        count=2u;
    }
    transfer_queue.endpoint_characteristics=endpoint_characteristics(device,0u,device.max_packet_zero,true);
    transfer_queue.endpoint_capabilities=endpoint_capabilities(device);
    transfer_queue.token=0u;
    if(!run_queue(count))return false;
    if(actual_out) {
        if(!length)*actual_out=0;
        else *actual_out=length-((transfer_descriptors[1].token>>16)&0x7FFFu);
    }
    return true;
}
bool control_request(const UsbDevice& device,u8 type,u8 request,u16 value,u16 index,void* data,u16 length,bool input) {
    SetupPacket setup={type,request,value,index,length};
    u32 actual=0;
    if(!control_transfer(device,setup,data,length,input,&actual))return false;
    return actual==length;
}

bool bulk_transfer(UsbDevice& device,u8 endpoint,u16 packet,void* data,u32 length,bool input,u32* actual_out) {
    if(!packet||packet>512u||length>0x7FFFu)return false;
    const u8 toggle=input?device.toggle_in:device.toggle_out;
    if(!fill_qtd(transfer_descriptors[0],input?1u:0u,data,length,toggle,true))return false;
    transfer_queue.endpoint_characteristics=endpoint_characteristics(device,endpoint,packet,false);
    transfer_queue.endpoint_capabilities=endpoint_capabilities(device);
    transfer_queue.token=(u32)toggle<<31;
    if(!run_queue(1u))return false;
    const u32 token=transfer_descriptors[0].token;
    const u32 actual=length-((token>>16)&0x7FFFu);
    if(actual_out)*actual_out=actual;
    const u8 next_toggle=(u8)((transfer_queue.token>>31)&1u);
    if(input)device.toggle_in=next_toggle;
    else device.toggle_out=next_toggle;
    return true;
}

bool add_hid_schedule(const UsbDevice& device) {
    if(hid_count>=MAX_HID_ENDPOINTS)return false;
    const int hid_id=usb_hid_register(USB_HID_EHCI,device.address,device.hid_interface,
        device.hid_protocol,device.hid_endpoint,device.hid_packet,device.hid_interval);
    if(hid_id<0)return false;
    EhciHidSlot& slot=hid_slots[hid_count];
    clear_memory(&slot,sizeof(slot));
    slot.hid_id=hid_id;slot.address=device.address;slot.endpoint=device.hid_endpoint;
    slot.protocol=device.hid_protocol;slot.packet=device.hid_packet;slot.active=true;
    slot.qtd.next=1u;slot.qtd.alternate=1u;
    slot.qtd.token=(1u<<7)|(3u<<10)|(1u<<8)|((u32)slot.packet<<16);
    slot.qtd.buffer[0]=physical(slot.report);
    slot.qh.horizontal=1u;
    slot.qh.endpoint_characteristics=endpoint_characteristics(device,slot.endpoint,slot.packet,false)|(1u<<14);
    slot.qh.endpoint_capabilities=endpoint_capabilities(device)|0x01u;
    slot.qh.current=0u;slot.qh.next=physical(&slot.qtd);slot.qh.alternate=1u;slot.qh.token=0u;
    ++hid_count;
    console_write_line(device.hid_protocol==1u?"USB HID: boot keyboard scheduled on EHCI.":"USB HID: boot mouse scheduled on EHCI.");
    return true;
}
bool enable_periodic_schedule() {
    if(!controller_ready||!hid_count)return true;
    for(u32 i=0;i<hid_count;++i) {
        hid_slots[i].qh.horizontal=(i+1u<hid_count)?(physical(&hid_slots[i+1u].qh)|0x02u):1u;
        asm volatile("":::"memory");
    }
    for(u32 i=0;i<1024u;++i)periodic_frame_list[i]=physical(&hid_slots[0].qh)|0x02u;
    asm volatile("":::"memory");
    mmio_write(operational+0x14u,physical(periodic_frame_list));
    u32 command=mmio_read(operational+EHCI_USBCMD)|CMD_PERIODIC_ENABLE;
    mmio_write(operational+EHCI_USBCMD,command);
    for(u32 spin=0;spin<2000000u;++spin) {
        if(mmio_read(operational+EHCI_USBSTS)&STS_PERIODIC) {periodic_ready=true;return true;}
        if(!(spin&0x3FFu))pause_cpu();
    }
    console_write_line("USB EHCI: periodic schedule failed to activate.");
    return false;
}

bool wait_device_settle() { return wait_ms(2u); }

bool read_device_descriptor(UsbDevice& device,u8* output,u16 length) {
    return control_request(device,0x80u,6u,0x0100u,0u,output,length,true);
}

u32 enumerate_device(u8 speed,u8 tt_hub,u8 tt_port,u32 depth);
bool scan_hub(u32 device_index,u32 depth) {
    if(device_index>=device_count||depth>=4u)return false;
    UsbDevice& hub=devices[device_index];
    if(!hub.is_hub)return false;
    clear_memory(hub_descriptor,sizeof(hub_descriptor));
    if(!control_request(hub,0xA0u,6u,0x2900u,0u,hub_descriptor,7u,true)) {
        console_write_line("USB EHCI: hub descriptor request failed.");
        return false;
    }
    const u8 ports=hub_descriptor[2];
    if(!ports||ports>15u)return false;
    hub.hub_ports=ports;
    if(hub_count<MAX_DEVICES) {
        HubRecord& record=hubs[hub_count++];record={};record.active=true;
        record.device_index=device_index;record.ports=ports;
    }
    HubRecord* hub_record=hub_count?&hubs[hub_count-1u]:0;
    for(u32 port=1u;port<=(u32)ports;++port) {
        if(!control_request(hub,0x23u,3u,8u,(u16)port,0,0u,false)) {
            console_write_line("USB EHCI: hub port power request failed.");
            continue;
        }
    }
    const u32 power_delay=(u32)hub_descriptor[5]*2u;
    if(!wait_ms(power_delay?power_delay:20u))return false;
    for(u32 port=1u;port<=(u32)ports;++port) {
        clear_memory(port_status,sizeof(port_status));
        if(!control_request(hub,0xA3u,0u,0u,(u16)port,port_status,4u,true))continue;
        u16 status=get16(port_status),change=get16(port_status+2u);
        if(!(status&1u))continue;
        if(hub_record)hub_record->connected_mask|=(u16)(1u<<(port-1u));
        if(change&1u)control_request(hub,0x23u,1u,16u,(u16)port,0,0u,false);
        if(!control_request(hub,0x23u,3u,4u,(u16)port,0,0u,false))continue;
        if(!wait_ms(50u))return false;
        clear_memory(port_status,sizeof(port_status));
        if(!control_request(hub,0xA3u,0u,0u,(u16)port,port_status,4u,true))continue;
        status=get16(port_status);change=get16(port_status+2u);
        if(!(status&1u)||!(status&2u))continue;
        if(change&(1u<<4))control_request(hub,0x23u,1u,20u,(u16)port,0,0u,false);
        if(change&1u)control_request(hub,0x23u,1u,16u,(u16)port,0,0u,false);
        // USB 2.0 hub PORT_STATUS: HIGH_SPEED is bit 10, LOW_SPEED is bit 9.
        const u8 child_speed=(status&(1u<<10))?USB_HIGH:((status&(1u<<9))?USB_LOW:USB_FULL);
        u8 tt_hub=0,tt_port=0;
        if(child_speed!=USB_HIGH) {
            if(hub.speed==USB_HIGH) { tt_hub=hub.address;tt_port=(u8)port; }
            else { tt_hub=hub.tt_hub;tt_port=hub.tt_port; }
        }
        enumerate_device(child_speed,tt_hub,tt_port,depth+1u);
    }
    return true;
}

bool discover_configuration(UsbDevice& device) {
    clear_memory(descriptor,9u);
    if(!control_request(device,0x80u,6u,0x0200u,0u,descriptor,9u,true))return false;
    const u32 total=get16(descriptor+2u);
    if(total<9u||total>sizeof(descriptor))return false;
    clear_memory(descriptor,total);
    if(!control_request(device,0x80u,6u,0x0200u,0u,descriptor,(u16)total,true))return false;
    device.configuration=descriptor[5];
    if(!device.configuration)return false;
    u8 interface_class=0,subclass=0,protocol=0,interface_number=0;
    for(u32 offset=0;offset+2u<=total;) {
        const u8 size=descriptor[offset],type=descriptor[offset+1u];
        if(size<2u||offset+size>total)return false;
        if(type==4u&&size>=9u) {
            interface_number=descriptor[offset+2u];
            interface_class=descriptor[offset+5u];
            subclass=descriptor[offset+6u];
            protocol=descriptor[offset+7u];
            if(interface_class==9u)device.is_hub=true;
            if(interface_class==8u&&subclass==6u&&protocol==0x50u)device.is_storage=true;
            if(interface_class==3u&&subclass==1u&&(protocol==1u||protocol==2u)) {
                device.is_hid=true;device.hid_interface=interface_number;device.hid_protocol=protocol;
            }
        } else if(type==5u&&size>=7u) {
            const u8 address=descriptor[offset+2u];
            const u8 attributes=descriptor[offset+3u]&3u;
            const u16 packet=get16(descriptor+offset+4u)&0x07FFu;
            if(device.is_storage&&interface_class==8u&&attributes==2u&&packet&&packet<=512u) {
                if(address&0x80u) { device.bulk_in=address;device.bulk_in_packet=packet; }
                else { device.bulk_out=address;device.bulk_out_packet=packet; }
            }
            if(device.is_hid&&interface_class==3u&&attributes==3u&&(address&0x80u)&&packet&&packet<=64u) {
                device.hid_endpoint=address;device.hid_packet=packet;device.hid_interval=descriptor[offset+6u];
            }
        }
        offset+=size;
    }
    if(!device.is_hub&&!device.is_storage&&!device.is_hid)return false;
    if(device.is_storage&&(!device.bulk_in||!device.bulk_out||!device.bulk_in_packet||!device.bulk_out_packet))return false;
    if(device.is_hid&&(!device.hid_endpoint||!device.hid_packet))return false;
    if(!control_request(device,0u,9u,device.configuration,0u,0,0u,false))return false;
    if(device.is_hid) {
        if(!control_request(device,0x21u,0x0Bu,0u,device.hid_interface,0,0u,false)) {
            console_write_line("USB EHCI: HID boot protocol setup failed.");
            device.is_hid=false;
        } else {
            // SET_IDLE is optional when reports are polled by the kernel.
            (void)control_request(device,0x21u,0x0Au,0u,device.hid_interface,0,0u,false);
        }
    }
    return device.is_hub||device.is_storage||device.is_hid;
}

u32 enumerate_device(u8 speed,u8 tt_hub,u8 tt_port,u32 depth) {
    if(device_count>=MAX_DEVICES||next_address>127u)return 0xFFFFFFFFu;
    UsbDevice device={};
    device.speed=speed;device.address=0;device.max_packet_zero=(speed==USB_HIGH)?64u:8u;
    device.tt_hub=tt_hub;device.tt_port=tt_port;
    u8 first[8]={};
    if(!read_device_descriptor(device,first,8u)) { console_write_line("USB EHCI: address-zero device descriptor request failed.");return 0xFFFFFFFFu; }
    const u8 max_packet=first[7];
    if(max_packet!=8u&&max_packet!=16u&&max_packet!=32u&&max_packet!=64u)return 0xFFFFFFFFu;
    if(speed==USB_HIGH&&max_packet!=64u)return 0xFFFFFFFFu;
    if(speed==USB_LOW&&max_packet!=8u)return 0xFFFFFFFFu;
    device.max_packet_zero=max_packet;
    clear_memory(descriptor,18u);
    if(!read_device_descriptor(device,descriptor,18u)||descriptor[0]<18u||descriptor[1]!=1u) { console_write_line("USB EHCI: full device descriptor request failed.");return 0xFFFFFFFFu; }
    device.vendor=get16(descriptor+8u);device.product=get16(descriptor+10u);
    const u8 address= (u8)next_address++;
    if(!control_request(device,0u,5u,address,0u,0,0u,false)||!wait_device_settle()) { console_write_line("USB EHCI: SET_ADDRESS failed.");return 0xFFFFFFFFu; }
    device.address=address;
    if(!discover_configuration(device)) { console_write_line("USB EHCI: configuration or BOT endpoint discovery failed.");return 0xFFFFFFFFu; }
    if(device_count>=MAX_DEVICES)return 0xFFFFFFFFu;
    const u32 index=device_count++;
    devices[index]=device;
    if(devices[index].is_hid&&!add_hid_schedule(devices[index]))
        console_write_line("USB EHCI: no free periodic HID endpoint slot.");
    if(device.is_storage&&!storage_ready) {
        u8 cdb[10]={0x25u,0,0,0,0,0,0,0,0,0};
        clear_memory(capacity_data,sizeof(capacity_data));
        CommandBlockWrapper cbw={};
        cbw.signature=CBW_SIGNATURE;cbw.tag=command_tag++;cbw.transfer_length=8u;
        cbw.flags=0x80u;cbw.lun=0;cbw.command_length=10u;
        for(u32 i=0;i<10u;++i)cbw.command[i]=cdb[i];
        clear_memory(cbw_data,sizeof(cbw_data));
        for(u32 i=0;i<31u;++i)((u8*)&cbw_data)[i]=((u8*)&cbw)[i];
        u32 actual=0;
        bool ok=bulk_transfer(devices[index],devices[index].bulk_out,devices[index].bulk_out_packet,cbw_data,31u,false,&actual)&&actual==31u;
        if(ok)ok=bulk_transfer(devices[index],devices[index].bulk_in,devices[index].bulk_in_packet,capacity_data,8u,true,&actual)&&actual==8u;
        clear_memory(csw_data,sizeof(csw_data));
        if(ok)ok=bulk_transfer(devices[index],devices[index].bulk_in,devices[index].bulk_in_packet,csw_data,13u,true,&actual)&&actual==13u;
        if(ok) {
            const u32 signature=get32(csw_data),tag=get32(csw_data+4u),residue=get32(csw_data+8u);
            ok=signature==CSW_SIGNATURE&&tag==cbw.tag&&!csw_data[12]&&!residue;
        }
        if(ok) {
            // SCSI READ CAPACITY(10) returns both fields in big-endian order.
            const u32 last=get_be32(capacity_data),block_size=get_be32(capacity_data+4u);
            log_hex("USB EHCI: last logical block=",last);
            log_hex("USB EHCI: logical block size=",block_size);
            if(block_size==512u&&last!=0xFFFFFFFFu) {
                devices[index].sectors=last+1u;storage_sectors=last+1u;
                storage_index=index;storage_ready=true;
            }
        }
    }
    if(devices[index].is_hub)scan_hub(index,depth);
    return index;
}

bool scsi_command(UsbDevice& device,const u8* cdb,u8 cdb_length,void* data,u32 length,bool input) {
    if(!cdb||!cdb_length||cdb_length>16u)return false;
    CommandBlockWrapper cbw={};
    cbw.signature=CBW_SIGNATURE;cbw.tag=command_tag++;cbw.transfer_length=length;
    cbw.flags=input?0x80u:0u;cbw.lun=0u;cbw.command_length=cdb_length;
    for(u32 i=0;i<16u;++i)cbw.command[i]=i<cdb_length?cdb[i]:0u;
    clear_memory(cbw_data,sizeof(cbw_data));
    for(u32 i=0;i<31u;++i)cbw_data[i]=((u8*)&cbw)[i];
    u32 actual=0;
    if(!bulk_transfer(device,device.bulk_out,device.bulk_out_packet,cbw_data,31u,false,&actual)||actual!=31u) {
        console_write_line("USB EHCI: BOT command block transfer failed.");
        return false;
    }
    if(length&&(!bulk_transfer(device,input?device.bulk_in:device.bulk_out,
        input?device.bulk_in_packet:device.bulk_out_packet,data,length,input,&actual)||actual!=length)) {
        console_write_line("USB EHCI: BOT data stage failed.");
        log_hex("USB EHCI: data bytes transferred=",actual);
        return false;
    }
    clear_memory(csw_data,sizeof(csw_data));
    if(!bulk_transfer(device,device.bulk_in,device.bulk_in_packet,csw_data,13u,true,&actual)||actual!=13u) {
        console_write_line("USB EHCI: BOT status wrapper transfer failed.");
        return false;
    }
    const u32 signature=get32(csw_data),tag=get32(csw_data+4u),residue=get32(csw_data+8u);
    if(signature!=CSW_SIGNATURE||tag!=cbw.tag||residue!=0u||csw_data[12]!=0u) {
        console_write_line("USB EHCI: BOT status wrapper validation failed.");
        log_hex("USB EHCI: CSW signature=",signature);
        log_hex("USB EHCI: CSW tag=",tag);
        log_hex("USB EHCI: expected tag=",cbw.tag);
        log_hex("USB EHCI: CSW residue=",residue);
        log_hex("USB EHCI: CSW status=",csw_data[12]);
        return false;
    }
    return true;
}

bool scan_root_ports();
bool disable_periodic_schedule() {
    if(!controller_ready||!periodic_ready)return true;
    u32 command=mmio_read(operational+EHCI_USBCMD)&~CMD_PERIODIC_ENABLE;
    mmio_write(operational+EHCI_USBCMD,command);
    for(u32 spin=0;spin<2000000u;++spin) {
        if(!(mmio_read(operational+EHCI_USBSTS)&STS_PERIODIC)) {
            periodic_ready=false;return true;
        }
        if(!(spin&0x3FFu))pause_cpu();
    }
    return false;
}
u8 get_root_connection_mask() {
    u8 mask=0;
    for(u32 p=0;p<port_count&&p<8u;++p)
        if(mmio_read(operational+EHCI_PORTSC+p*4u)&PORT_CONNECT)mask|=(u8)(1u<<p);
    return mask;
}
bool hub_topology_changed() {
    for(u32 h=0;h<hub_count;++h) {
        const HubRecord& record=hubs[h];
        if(!record.active||record.device_index>=device_count)continue;
        UsbDevice& hub=devices[record.device_index];
        for(u32 port=1u;port<=(u32)record.ports;++port) {
            clear_memory(port_status,sizeof(port_status));
            if(!control_request(hub,0xA3u,0u,0u,(u16)port,port_status,4u,true))continue;
            const u16 status=get16(port_status),change=get16(port_status+2u);
            const bool connected=(status&1u)!=0;
            const bool was_connected=(record.connected_mask&(1u<<(port-1u)))!=0;
            bool connection_change=false;
            if(change&1u) {
                connection_change=control_request(hub,0x23u,1u,16u,(u16)port,0,0u,false);
            }
            if(connected!=was_connected||connection_change)return true;
        }
    }
    return false;
}
void rescan_ehci_topology() {
    if(hotplug_rescanning||!controller_ready)return;
    hotplug_rescanning=true;
    const u32 old_hid=hid_count,old_hubs=hub_count;const bool old_storage=storage_ready;
    if(!disable_periodic_schedule()) {
        console_write_line("USB EHCI: hot-plug rescan deferred; periodic schedule is busy.");
        hotplug_rescanning=false;return;
    }
    usb_hid_unregister_controller(USB_HID_EHCI);
    for(u32 i=0;i<1024u;++i)periodic_frame_list[i]=1u;
    for(u32 i=0;i<MAX_HID_ENDPOINTS;++i)hid_slots[i]={};
    for(u32 i=0;i<MAX_DEVICES;++i)hubs[i]={};
    hid_count=0;hub_count=0;device_count=0;next_address=1u;
    storage_index=0xFFFFFFFFu;storage_sectors=0;storage_ready=false;command_tag=1u;
    scan_root_ports();
    if(hid_count)enable_periodic_schedule();
    root_connect_mask=get_root_connection_mask();
    const bool attached=(hid_count>old_hid)||(hub_count>old_hubs)||(storage_ready&&!old_storage);
    usb_hid_hotplug_notice(USB_HID_EHCI,attached);
    hotplug_rescanning=false;
}

bool scan_root_ports() {
    bool found=false;
    for(u32 port=0;port<port_count;++port) {
        const u32 offset=operational+EHCI_PORTSC+port*4u;
        u32 value=mmio_read(offset);
        log_port(port,value);
        if(!(value&PORT_CONNECT))continue;
        // PORTSC change bits are write-one-to-clear: never echo the bits
        // read from the controller when changing reset/power state.
        value=(value&~(PORT_RESET|PORT_OWNER|PORT_CHANGE))|PORT_POWER;
        mmio_write(offset,value);
        if(!wait_ms(10u)) { console_write_line("USB EHCI: timeout before root port reset.");continue; }
        value=mmio_read(offset);
        value=(value&~(PORT_OWNER|PORT_CHANGE))|PORT_RESET;
        mmio_write(offset,value);
        if(!wait_ms(50u)) { console_write_line("USB EHCI: timeout while root port reset was asserted.");continue; }
        value=mmio_read(offset);
        value&=~(PORT_RESET|PORT_CHANGE);
        mmio_write(offset,value);
        if(!wait_ms(10u)) { console_write_line("USB EHCI: timeout after clearing root port reset.");continue; }
        value=mmio_read(offset);
        log_port(port,value);
        if(!(value&PORT_CONNECT))continue;
        if(!(value&PORT_ENABLE)) {
            // EHCI hands full/low-speed root-port devices to a companion UHCI/OHCI.
            log_port(port,value|PORT_OWNER);
            mmio_write(offset,(value&~(PORT_RESET|PORT_CHANGE))|PORT_OWNER);
            continue;
        }
        const u32 index=enumerate_device(USB_HIGH,0u,0u,0u);
        if(index!=0xFFFFFFFFu)found=true;
        else console_write_line("USB EHCI: connected root device could not be enumerated.");
    }
    return found;
}
}

bool usb_ehci_mass_storage_stop() {
    quiescing=true;storage_ready=false;
    if(mapped_controller_base&&operational){
        mmio_write(operational+EHCI_USBINTR,0u);
        u32 command=mmio_read(operational+EHCI_USBCMD);
        command&=~(CMD_RUN|CMD_ASYNC_ENABLE|CMD_PERIODIC_ENABLE);
        mmio_write(operational+EHCI_USBCMD,command);
        bool quiet=false;
        for(u32 spin=0;spin<2000000u;++spin){
            const u32 status=mmio_read(operational+EHCI_USBSTS);
            if((status&STS_HALTED)&&!(status&(STS_ASYNC|STS_PERIODIC))){quiet=true;break;}
            if(!(spin&0x3FFu))pause_cpu();
        }
        if(!quiet)return false;
    }
    if(controller_device_valid){
        const u16 command=(u16)pci_config_read32(&controller_device,0x04u);
        pci_config_write16(&controller_device,0x04u,(u16)(command&~0x0004u));
    }
    if(mapped_controller_base&&operational){
        mmio_write(operational+EHCI_USBCMD,CMD_RESET);
        bool reset=false;
        for(u32 spin=0;spin<2000000u;++spin){
            if(!(mmio_read(operational+EHCI_USBCMD)&CMD_RESET)){reset=true;break;}
            if(!(spin&0x3FFu))pause_cpu();
        }
        if(!reset)return false;
    }
    if(mapped_controller_base&&!driver_resource_unmap_mmio(mapped_controller_base,0x1000u))return false;
    if(controller_device_valid){
        const u16 command=(u16)pci_config_read32(&controller_device,0x04u);
        pci_config_write16(&controller_device,0x04u,(u16)(command&~0x0002u));
    }
    usb_hid_unregister_controller(USB_HID_EHCI);
    controller_ready=false;storage_ready=false;periodic_ready=false;
    storage_sectors=0;storage_index=0xFFFFFFFFu;device_count=0;next_address=1u;
    hid_count=0;hub_count=0;port_count=0;root_connect_mask=0;hotplug_rescanning=false;
    mapped_controller_base=0;controller_device_valid=false;registers=0;operational=0;quiescing=false;
    for(u32 i=0;i<MAX_HID_ENDPOINTS;++i)hid_slots[i]={};
    for(u32 i=0;i<MAX_DEVICES;++i){hubs[i]={};devices[i]={};}
    for(u32 i=0;i<1024u;++i)periodic_frame_list[i]=1u;
    async_queue={};transfer_queue={};
    return true;
}

bool usb_ehci_mass_storage_init() {
    if(mapped_controller_base)return false;
    quiescing=false;controller_ready=false;storage_ready=false;storage_sectors=0;periodic_ready=false;
    storage_index=0xFFFFFFFFu;device_count=0;next_address=1u;command_tag=1u;hid_count=0;hub_count=0;
    root_connect_mask=0;last_hotplug_tick=0;hotplug_rescanning=false;
    for(u32 i=0;i<MAX_HID_ENDPOINTS;++i)hid_slots[i]={};
    for(u32 i=0;i<MAX_DEVICES;++i)hubs[i]={};
    console_write_line("USB EHCI: scanning PCI for USB 2.0 controllers...");
    u32 bar=0,hcs=0,hcc=0;
    if(!find_controller(&bar,&hcs,&hcc)) {
        console_write_line("USB EHCI: no usable EHCI controller found.");
        return false;
    }
    console_write_line("USB EHCI: controller found; initializing asynchronous schedule...");
    if(!start_controller(hcs)) {
        console_write_line("USB EHCI: controller initialization failed.");
        return false;
    }
    console_write_line("USB EHCI: scanning high-speed root ports and downstream hubs...");
    scan_root_ports();
    if(hid_count&&!enable_periodic_schedule())console_write_line("USB EHCI: HID periodic schedule unavailable.");
    root_connect_mask=get_root_connection_mask();
    if(!storage_ready&&!hid_count) {
        console_write_line("USB EHCI: no supported storage or HID device found.");
        return false;
    }
    if(storage_ready)console_write_line("USB EHCI: USB 2.0 mass-storage device ready.");
    return true;
}

bool usb_ehci_mass_storage_read(u32 lba,u8* buffer) {
    if(!storage_ready||!buffer||lba>=storage_sectors||storage_index>=device_count)return false;
    const u8 cdb[10]={0x28u,0u,(u8)(lba>>24),(u8)(lba>>16),(u8)(lba>>8),(u8)lba,0u,0u,1u,0u};
    if(!scsi_command(devices[storage_index],cdb,10u,sector_bounce,512u,true)) {
        console_write_line("USB EHCI: READ(10) failed.");
        log_hex("USB EHCI: failed read LBA=",lba);
        return false;
    }
    for(u32 i=0;i<512u;++i)buffer[i]=sector_bounce[i];
    if(lba==0u) {
        log_hex("USB EHCI: MBR signature=",((u32)buffer[510]<<8)|buffer[511]);
        log_hex("USB EHCI: MBR partition type=",buffer[450]);
        log_hex("USB EHCI: MBR first partition LBA=",(u32)buffer[454]|((u32)buffer[455]<<8)|((u32)buffer[456]<<16)|((u32)buffer[457]<<24));
    }
    return true;
}
bool usb_ehci_mass_storage_write(u32 lba,const u8* buffer) {
    if(!storage_ready||!buffer||lba>=storage_sectors||storage_index>=device_count)return false;
    for(u32 i=0;i<512u;++i)sector_bounce[i]=buffer[i];
    const u8 cdb[10]={0x2Au,0u,(u8)(lba>>24),(u8)(lba>>16),(u8)(lba>>8),(u8)lba,0u,0u,1u,0u};
    return scsi_command(devices[storage_index],cdb,10u,sector_bounce,512u,false);
}
u32 usb_ehci_mass_storage_sector_count() { return storage_ready?storage_sectors:0u; }

void usb_ehci_poll() {
    if(!controller_ready||quiescing)return;
    if(periodic_ready)for(u32 i=0;i<hid_count;++i) {
        EhciHidSlot& slot=hid_slots[i];if(!slot.active)continue;
        const u32 token=slot.qh.token;
        if(token&(1u<<7))continue;
        const u32 remaining=(token>>16)&0x7FFFu;
        const u32 actual=remaining<=slot.packet?slot.packet-remaining:0u;
        if(!(token&0x7Cu)&&actual&&actual<=sizeof(slot.report))
            usb_hid_report(slot.hid_id,slot.report,actual);
        slot.toggle=(u8)((token>>31)&1u);
        slot.qtd.next=1u;slot.qtd.alternate=1u;
        slot.qtd.token=(1u<<7)|(3u<<10)|(1u<<8)|((u32)slot.packet<<16)|((u32)slot.toggle<<31);
        slot.qtd.buffer[0]=physical(slot.report);
        slot.qh.current=0u;slot.qh.next=physical(&slot.qtd);slot.qh.alternate=1u;
        slot.qh.token=0u;slot.qh.buffer[0]=physical(slot.report);
        asm volatile("":::"memory");
    }
    const u32 now=service_uptime_ticks();
    if((u32)(now-last_hotplug_tick)>=100u&&!hotplug_rescanning) {
        last_hotplug_tick=now;
        if(get_root_connection_mask()!=root_connect_mask||hub_topology_changed())
            rescan_ehci_topology();
    }
}
