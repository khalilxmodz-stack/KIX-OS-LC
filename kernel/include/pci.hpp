#ifndef KIX_PCI_HPP
#define KIX_PCI_HPP
#include "types.hpp"
struct PciDevice {
    u8 bus, slot, function, revision;
    u8 programming_interface, subclass, class_code, header_type;
    u16 vendor_id, device_id;
    u32 bars[6];
    u8 interrupt_line, interrupt_pin;
};
void pci_init();
u32 pci_device_count();
bool pci_device_at(u32 index,PciDevice* result);
bool pci_find_device(u16 vendor_id, u16 device_id, PciDevice* result);
bool pci_find_class(u8 class_code,u8 subclass,PciDevice* result);
u32 pci_config_read32(const PciDevice* device, u8 offset);
void pci_config_write16(const PciDevice* device, u8 offset, u16 value);
void pci_list();
#endif
