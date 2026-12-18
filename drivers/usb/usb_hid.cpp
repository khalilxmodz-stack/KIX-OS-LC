#include "usb_hid.hpp"
#include "console.hpp"
#include "keyboard.hpp"

namespace {
const u32 MAX_HID_DEVICES=16u;
const u32 KEY_QUEUE_SIZE=64u;
struct HidDevice {
    bool active;
    u8 controller,address,interface_number,protocol,endpoint,interval;
    u16 packet;
    u8 previous[8];
    bool caps_lock;
    u8 mouse_buttons;
};
HidDevice devices[MAX_HID_DEVICES];
int key_queue[KEY_QUEUE_SIZE];
u32 key_read=0,key_write=0;
i32 mouse_dx=0,mouse_dy=0,mouse_wheel=0;
u32 hotplug_events=0,keyboard_reports=0,mouse_reports=0,mouse_wheel_reports=0;
void add_mouse_delta(i32* target,i32 delta) {
    if(!target)return;
    const i32 limit=32767;
    if(delta>0&&*target>limit-delta)*target=limit;
    else if(delta<0&&*target< -limit-delta)*target=-limit;
    else *target+=delta;
}
void write_number(u32 value) {
    char digits[11];u32 count=0;
    if(!value){console_put_char('0');return;}
    while(value&&count<sizeof(digits)){digits[count++]=(char)('0'+value%10u);value/=10u;}
    while(count)console_put_char(digits[--count]);
}

bool contains_key(const u8* report,u8 key) {
    for(u32 i=2;i<8u;++i)if(report[i]==key)return true;
    return false;
}
void enqueue_key(int key) {
    if(!key)return;
    const u32 next=(key_write+1u)%KEY_QUEUE_SIZE;
    if(next==key_read)return;
    key_queue[key_write]=key;
    key_write=next;
}
int translate_key(u8 usage,u8 modifiers,bool caps) {
    return keyboard_translate_hid_key(usage,modifiers,caps);
}
}
int usb_hid_register(u8 controller,u8 address,u8 interface_number,u8 protocol,
                     u8 endpoint,u16 packet,u8 interval) {
    if((protocol!=1u&&protocol!=2u)||!(endpoint&0x80u)||!packet||packet>64u)return -1;
    for(u32 i=0;i<MAX_HID_DEVICES;++i) {
        if(devices[i].active&&devices[i].controller==controller&&
           devices[i].address==address&&devices[i].interface_number==interface_number)return (int)i;
    }
    for(u32 i=0;i<MAX_HID_DEVICES;++i) {
        if(!devices[i].active) {
            devices[i]={};
            devices[i].active=true;
            devices[i].controller=controller;
            devices[i].address=address;
            devices[i].interface_number=interface_number;
            devices[i].protocol=protocol;
            devices[i].endpoint=endpoint;
            devices[i].packet=packet;
            devices[i].interval=interval?interval:1u;
            return (int)i;
        }
    }
    return -1;
}
void usb_hid_unregister(int slot) {
    if(slot<0||(u32)slot>=MAX_HID_DEVICES)return;
    devices[slot].active=false;
    for(u32 i=0;i<sizeof(devices[slot].previous);++i)devices[slot].previous[i]=0;
}
void usb_hid_unregister_controller(u8 controller) {
    for(u32 i=0;i<MAX_HID_DEVICES;++i)if(devices[i].active&&devices[i].controller==controller)
        usb_hid_unregister((int)i);
}
void usb_hid_report(int slot,const u8* report,u32 length) {
    if(slot<0||(u32)slot>=MAX_HID_DEVICES||!devices[slot].active||!report)return;
    HidDevice& device=devices[slot];
    if(device.protocol==1u&&length>=8u) {
        ++keyboard_reports;
        const u8 modifiers=report[0];
        if(!contains_key(device.previous,0x39u)&&contains_key(report,0x39u))
            device.caps_lock=!device.caps_lock;
        for(u32 i=2;i<8u;++i) {
            const u8 usage=report[i];
            if(!usage||usage==1u)continue;
            if(!contains_key(device.previous,usage))
                enqueue_key(translate_key(usage,modifiers,device.caps_lock));
        }
        for(u32 i=0;i<8u;++i)device.previous[i]=report[i];
    } else if(device.protocol==2u&&length>=3u) {
        ++mouse_reports;
        // Keep independent button state for each connected mouse.
        device.mouse_buttons=(u8)(report[0]&0x1Fu);
        add_mouse_delta(&mouse_dx,(i8)report[1]);
        add_mouse_delta(&mouse_dy,(i8)report[2]);
        // A number of boot-compatible devices append a signed wheel byte.
        if(length>=4u) {
            const i8 wheel=(i8)report[3];
            if(wheel){add_mouse_delta(&mouse_wheel,wheel);++mouse_wheel_reports;}
        }
    }
}
int usb_hid_get_key() {
    if(key_read==key_write)return 0;
    const int value=key_queue[key_read];
    key_read=(key_read+1u)%KEY_QUEUE_SIZE;
    return value;
}
void usb_hid_mouse_read(i32* dx,i32* dy,u8* buttons) {
    u8 combined_buttons=0;
    for(u32 i=0;i<MAX_HID_DEVICES;++i)
        if(devices[i].active&&devices[i].protocol==2u)
            combined_buttons=(u8)(combined_buttons|devices[i].mouse_buttons);
    if(dx)*dx=mouse_dx;
    if(dy)*dy=mouse_dy;
    if(buttons)*buttons=combined_buttons;
    mouse_dx=0;mouse_dy=0;
}
void usb_hid_mouse_wheel_read(i32* wheel) {
    if(wheel)*wheel=mouse_wheel;
    mouse_wheel=0;
}
u32 usb_hid_device_count() {
    u32 count=0;for(u32 i=0;i<MAX_HID_DEVICES;++i)if(devices[i].active)++count;return count;
}
u32 usb_hid_mouse_count() {
    u32 count=0;
    for(u32 i=0;i<MAX_HID_DEVICES;++i)
        if(devices[i].active&&devices[i].protocol==2u)++count;
    return count;
}
void usb_hid_mouse_stats() {
    console_write("USB HID mice: ");write_number(usb_hid_mouse_count());
    console_write(" reports: ");write_number(mouse_reports);
    console_write(" wheel reports: ");write_number(mouse_wheel_reports);
    console_write_line("");
}

bool usb_hid_mouse_self_test() {
    HidDevice saved_devices[MAX_HID_DEVICES];
    for(u32 i=0;i<MAX_HID_DEVICES;++i)saved_devices[i]=devices[i];
    const i32 saved_dx=mouse_dx,saved_dy=mouse_dy,saved_wheel=mouse_wheel;
    const u32 saved_reports=mouse_reports,saved_wheel_reports=mouse_wheel_reports;

    for(u32 i=0;i<MAX_HID_DEVICES;++i)devices[i]={};
    mouse_dx=mouse_dy=mouse_wheel=0;
    mouse_reports=mouse_wheel_reports=0;

    const int first=usb_hid_register(USB_HID_UHCI,0x7Eu,0u,2u,0x81u,4u,1u);
    const int second=usb_hid_register(USB_HID_EHCI,0x7Du,0u,2u,0x82u,4u,1u);
    const u8 first_report[4]={0x11u,10u,(u8)-4,2u};
    const u8 second_report[4]={0x04u,(u8)-3,5u,(u8)-1};
    bool ok=first>=0&&second>=0;
    if(ok) {
        usb_hid_report(first,first_report,sizeof(first_report));
        usb_hid_report(second,second_report,sizeof(second_report));
        i32 dx=0,dy=0,wheel=0;u8 buttons=0;
        usb_hid_mouse_read(&dx,&dy,&buttons);
        usb_hid_mouse_wheel_read(&wheel);
        ok=dx==7&&dy==1&&wheel==1&&buttons==0x15u&&
           usb_hid_mouse_count()==2u&&mouse_reports==2u&&mouse_wheel_reports==2u;
    }
    if(first>=0)usb_hid_unregister(first);
    if(second>=0) {
        const u8 release_report[4]={0u,0u,0u,0u};
        usb_hid_report(second,release_report,sizeof(release_report));
        i32 dx=0,dy=0;u8 buttons=0;
        usb_hid_mouse_read(&dx,&dy,&buttons);
        if(buttons!=0u)ok=false;
        usb_hid_unregister(second);
    }

    for(u32 i=0;i<MAX_HID_DEVICES;++i)devices[i]=saved_devices[i];
    mouse_dx=saved_dx;mouse_dy=saved_dy;mouse_wheel=saved_wheel;
    mouse_reports=saved_reports;mouse_wheel_reports=saved_wheel_reports;
    return ok;
}
void usb_hid_hotplug_notice(u8 controller,bool attached) {
    ++hotplug_events;
    console_write("USB hot-plug: ");
    console_write(controller==USB_HID_EHCI?"EHCI ":"UHCI ");
    console_write_line(attached?"device connected; topology rescanned.":"device disconnected; topology rescanned.");
}
u32 usb_hid_hotplug_event_count() { return hotplug_events; }
void usb_hid_stats() {
    console_write("USB HID reports: Keyboard=");
    write_number(keyboard_reports);
    console_write(" Mouse=");
    write_number(mouse_reports);
    console_write(" Hotplug=");
    write_number(hotplug_events);
    console_write_line("");
    usb_hid_mouse_stats();
}
void usb_hid_list() {
    console_write_line("USB HID DEVICES");
    for(u32 i=0;i<MAX_HID_DEVICES;++i)if(devices[i].active) {
        const HidDevice& d=devices[i];
        console_write(d.protocol==1u?"Keyboard":"Mouse");
        console_write(" controller=");
        console_write(d.controller==USB_HID_EHCI?"EHCI":"UHCI");
        console_write(" address=");
        console_put_char((char)('0'+(d.address/10u)));
        console_put_char((char)('0'+(d.address%10u)));
        console_write(" endpoint=");
        console_put_char((char)('0'+(d.endpoint&15u)));
        console_write_line("");
    }
    const u32 count=usb_hid_device_count();
    console_write("USB HID device count: ");
    char digits[4];u32 n=0,value=count;
    if(!value)console_put_char('0');
    else {while(value&&n<3u){digits[n++]=(char)('0'+value%10u);value/=10u;}while(n)console_put_char(digits[--n]);}
    console_write_line("");
    if(!count)console_write_line("No USB boot-protocol HID devices.");
}
