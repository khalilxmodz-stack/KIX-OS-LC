#ifndef KIX_USB_HID_HPP
#define KIX_USB_HID_HPP
#include "types.hpp"

enum UsbHidController {
    USB_HID_UHCI = 1,
    USB_HID_EHCI = 2
};

int usb_hid_register(u8 controller,u8 address,u8 interface_number,u8 protocol,
                     u8 endpoint,u16 packet,u8 interval);
void usb_hid_unregister(int slot);
void usb_hid_unregister_controller(u8 controller);
void usb_hid_report(int slot,const u8* report,u32 length);
int usb_hid_get_key();
void usb_hid_mouse_read(i32* dx,i32* dy,u8* buttons);
void usb_hid_mouse_wheel_read(i32* wheel);
void usb_hid_mouse_stats();
bool usb_hid_mouse_self_test();
u32 usb_hid_mouse_count();
u32 usb_hid_device_count();
void usb_hid_hotplug_notice(u8 controller,bool attached);
u32 usb_hid_hotplug_event_count();
void usb_hid_list();
void usb_hid_stats();

void usb_uhci_poll();
void usb_ehci_poll();
void usb_poll();

#endif
