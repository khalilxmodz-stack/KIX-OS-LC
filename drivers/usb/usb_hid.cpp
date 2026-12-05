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
};
HidDevice devices[MAX_HID_DEVICES];
int key_queue[KEY_QUEUE_SIZE];
u32 key_read=0,key_write=0;
i32 mouse_dx=0,mouse_dy=0;
u8 mouse_buttons=0;
u32 hotplug_events=0,keyboard_reports=0,mouse_reports=0;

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
    const bool shift=(modifiers&0x22u)!=0;
    const bool control=(modifiers&0x11u)!=0;
    char value=0;
    if(usage>=0x04u&&usage<=0x1Du) {
        value=(char)('a'+usage-0x04u);
        if(shift!=caps)value=(char)(value-'a'+'A');
    } else if(usage>=0x1Eu&&usage<=0x26u) {
        static const char digits[]="123456789";
        static const char shifted[]="!@#$%^&*(";
        value=shift?shifted[usage-0x1Eu]:digits[usage-0x1Eu];
    } else if(usage==0x27u)value=shift?')':'0';
    else {
        switch(usage) {
            case 0x28u:return '\n';
            case 0x29u:return 27;
            case 0x2Au:return '\b';
            case 0x2Bu:return '\t';
            case 0x2Cu:return ' ';
            case 0x2Du:value=shift?'_':'-';break;
            case 0x2Eu:value=shift?'+':'=';break;
            case 0x2Fu:value=shift?'{':'[';break;
            case 0x30u:value=shift?'}':']';break;
            case 0x31u:value=shift?'|':'\\';break;
            case 0x33u:value=shift?':':';';break;
            case 0x34u:value=shift?'"':'\'';break;
            case 0x35u:value=shift?'~':'`';break;
            case 0x36u:value=shift?'<':',';break;
            case 0x37u:value=shift?'>':'.';break;
            case 0x38u:value=shift?'?':'/';break;
            case 0x4Fu:return KEY_RIGHT;
            case 0x50u:return KEY_LEFT;
            case 0x51u:return KEY_DOWN;
            case 0x52u:return KEY_UP;
            case 0x4Au:return KEY_HOME;
            case 0x4Du:return KEY_END;
            case 0x4Bu:return KEY_PAGE_UP;
            case 0x4Eu:return KEY_PAGE_DOWN;
            case 0x4Cu:return KEY_DELETE;
            default:return 0;
        }
    }
    if(control&&value>='a'&&value<='z')return value-'a'+1;
    if(control&&value>='A'&&value<='Z')return value-'A'+1;
    return (int)(u8)value;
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
        mouse_buttons=report[0];
        mouse_dx+=(i8)report[1];
        mouse_dy+=(i8)report[2];
    }
}
int usb_hid_get_key() {
    if(key_read==key_write)return 0;
    const int value=key_queue[key_read];
    key_read=(key_read+1u)%KEY_QUEUE_SIZE;
    return value;
}
void usb_hid_mouse_read(i32* dx,i32* dy,u8* buttons) {
    if(dx)*dx=mouse_dx;
    if(dy)*dy=mouse_dy;
    if(buttons)*buttons=mouse_buttons;
    mouse_dx=0;mouse_dy=0;
}
u32 usb_hid_device_count() {
    u32 count=0;for(u32 i=0;i<MAX_HID_DEVICES;++i)if(devices[i].active)++count;return count;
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
    char digits[11];u32 n=0,value=keyboard_reports;
    if(!value)console_put_char('0');
    else {while(value&&n<10u){digits[n++]=(char)('0'+value%10u);value/=10u;}while(n)console_put_char(digits[--n]);}
    console_write(" Mouse=");
    n=0;value=mouse_reports;
    if(!value)console_put_char('0');
    else {while(value&&n<10u){digits[n++]=(char)('0'+value%10u);value/=10u;}while(n)console_put_char(digits[--n]);}
    console_write(" Hotplug=");
    n=0;value=hotplug_events;
    if(!value)console_put_char('0');
    else {while(value&&n<10u){digits[n++]=(char)('0'+value%10u);value/=10u;}while(n)console_put_char(digits[--n]);}
    console_write_line("");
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
