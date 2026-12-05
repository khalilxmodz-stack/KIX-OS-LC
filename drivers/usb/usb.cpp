#include "usb_hid.hpp"
void usb_uhci_poll();
void usb_ehci_poll();
void usb_poll() { usb_ehci_poll(); usb_uhci_poll(); }
