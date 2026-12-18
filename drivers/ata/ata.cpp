#include "block.hpp"
#include "filesystem.hpp"

bool usb_ehci_mass_storage_init();
bool usb_ehci_mass_storage_read(u32 lba,u8* buffer);
bool usb_ehci_mass_storage_write(u32 lba,const u8* buffer);
u32 usb_ehci_mass_storage_sector_count();
bool usb_ehci_mass_storage_stop();
bool usb_mass_storage_init();
bool usb_uhci_shutdown();
bool usb_mass_storage_read(u32 lba,u8* buffer);
bool usb_mass_storage_read_sectors(u32 lba,u32 count,u8* buffer);
bool usb_mass_storage_write(u32 lba,const u8* buffer);
u32 usb_mass_storage_sector_count();

namespace {
    const u16 PRIMARY_BASE = 0x1F0;
    const u16 SECONDARY_BASE = 0x170;
    const u16 PRIMARY_CONTROL = 0x3F6;
    const u16 SECONDARY_CONTROL = 0x376;
    const u32 ATA_TIMEOUT = 1000000u;

    struct AtaDevice {
        u16 base;
        u16 control;
        u8 drive;
        u32 sectors;
        bool present;
    };

    AtaDevice devices[4];
    int active_device = -1;
    bool using_usb = false;
    bool using_ehci = false;
    bool block_initialized = false;

    inline u8 inb(u16 port) {
        u8 value;
        asm volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
        return value;
    }

    inline void outb(u16 port, u8 value) {
        asm volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
    }

    inline u16 inw(u16 port) {
        u16 value;
        asm volatile ("inw %1, %0" : "=a"(value) : "Nd"(port));
        return value;
    }

    inline void outw(u16 port, u16 value) {
        asm volatile ("outw %0, %1" : : "a"(value), "Nd"(port));
    }

    void io_delay(u16 control) {
        (void)inb(control);
        (void)inb(control);
        (void)inb(control);
        (void)inb(control);
    }

    bool wait_not_busy(const AtaDevice& device, bool require_data) {
        for (u32 i = 0; i < ATA_TIMEOUT; ++i) {
            const u8 status = inb((u16)(device.base + 7u));
            if (status == 0 || status == 0xFFu) {
                return false;
            }
            if ((status & 0x80u) != 0) {
                continue;
            }
            if ((status & 0x21u) != 0) {
                return false;
            }
            if (!require_data || (status & 0x08u) != 0) {
                return true;
            }
        }
        return false;
    }

    bool identify(AtaDevice& device) {
        outb(device.control, 0x02);
        outb((u16)(device.base + 6u), (u8)(0xA0u | (device.drive << 4)));
        io_delay(device.control);
        outb((u16)(device.base + 2u), 0);
        outb((u16)(device.base + 3u), 0);
        outb((u16)(device.base + 4u), 0);
        outb((u16)(device.base + 5u), 0);
        outb((u16)(device.base + 7u), 0xEC);

        u8 status = inb((u16)(device.base + 7u));
        if (status == 0 || status == 0xFFu) {
            return false;
        }

        for (u32 i = 0; i < ATA_TIMEOUT; ++i) {
            status = inb((u16)(device.base + 7u));
            if ((status & 0x80u) == 0) {
                break;
            }
        }

        if ((status & 0x01u) != 0 || (status & 0x08u) == 0) {
            return false;
        }

        u16 identify_data[256];
        for (u32 i = 0; i < 256u; ++i) {
            identify_data[i] = inw(device.base);
        }

        device.sectors = (u32)identify_data[60] | ((u32)identify_data[61] << 16);
        device.present = device.sectors != 0;
        return device.present;
    }

    bool select_lba28(const AtaDevice& device, u32 lba) {
        if (lba >= 0x10000000u || lba >= device.sectors) {
            return false;
        }

        outb((u16)(device.base + 6u),
             (u8)(0xE0u | (device.drive << 4) | ((lba >> 24) & 0x0Fu)));
        io_delay(device.control);
        outb((u16)(device.base + 2u), 1);
        outb((u16)(device.base + 3u), (u8)(lba & 0xFFu));
        outb((u16)(device.base + 4u), (u8)((lba >> 8) & 0xFFu));
        outb((u16)(device.base + 5u), (u8)((lba >> 16) & 0xFFu));
        return true;
    }
}

bool block_init() {
    if (block_initialized) return using_usb || active_device >= 0;
    active_device = -1;
    using_usb = false;
    using_ehci = false;

    // Start both host-controller families independently. EHCI may own a
    // high-speed storage device while a companion UHCI controller owns a
    // full-/low-speed HID keyboard or mouse.
    const bool ehci_started = usb_ehci_mass_storage_init();
    const u32 ehci_sectors = usb_ehci_mass_storage_sector_count();
    const bool uhci_started = usb_mass_storage_init();
    const u32 uhci_sectors = usb_mass_storage_sector_count();

    if (ehci_started && ehci_sectors) {
        using_usb = true;
        using_ehci = true;
        block_initialized = true;
        return true;
    }
    if (uhci_started && uhci_sectors) {
        using_usb = true;
        block_initialized = true;
        return true;
    }
    devices[0] = {PRIMARY_BASE, PRIMARY_CONTROL, 0, 0, false};
    devices[1] = {PRIMARY_BASE, PRIMARY_CONTROL, 1, 0, false};
    devices[2] = {SECONDARY_BASE, SECONDARY_CONTROL, 0, 0, false};
    devices[3] = {SECONDARY_BASE, SECONDARY_CONTROL, 1, 0, false};
    for (int i = 0; i < 4; ++i) {
        if (identify(devices[i])) {
            active_device = i;
            block_initialized = true;
            return true;
        }
    }
    block_initialized = true;
    return false;
}

bool block_shutdown() {
    if (filesystem_ready()) return false;
    const bool uhci_stopped = usb_uhci_shutdown();
    const bool ehci_stopped = usb_ehci_mass_storage_stop();
    if (!uhci_stopped || !ehci_stopped) return false;
    active_device = -1;
    using_usb = false;
    using_ehci = false;
    block_initialized = false;
    for (u32 i = 0; i < 4u; ++i) devices[i] = {0, 0, 0, 0, false};
    return true;
}

bool block_read(u32 lba, u8* buffer) {
    if (buffer == 0) return false;
    if (using_usb) return using_ehci ? usb_ehci_mass_storage_read(lba,buffer) : usb_mass_storage_read(lba,buffer);
    if (active_device < 0) return false;
    AtaDevice& device = devices[active_device];
    if (!select_lba28(device, lba)) return false;
    outb((u16)(device.base + 7u), 0x20);
    if (!wait_not_busy(device, true)) return false;
    for (u32 i = 0; i < 256u; ++i) {
        const u16 value = inw(device.base);
        buffer[i * 2u] = (u8)(value & 0xFFu);
        buffer[i * 2u + 1u] = (u8)(value >> 8);
    }
    return wait_not_busy(device, false);
}

bool block_read_sectors(u32 lba, u32 count, u8* buffer) {
    if (!buffer || !count || count > 8u || lba > 0xFFFFFFFFu - (count - 1u)) {
        return false;
    }
    if (using_usb && !using_ehci) {
        return usb_mass_storage_read_sectors(lba, count, buffer);
    }
    // EHCI and ATA keep their proven single-sector paths until their own
    // multi-block command implementations are enabled.
    for (u32 i = 0; i < count; ++i) {
        if (!block_read(lba + i, buffer + i * 512u)) return false;
    }
    return true;
}

bool block_write(u32 lba, const u8* buffer) {
    if (buffer == 0) return false;
    if (using_usb) return using_ehci ? usb_ehci_mass_storage_write(lba,buffer) : usb_mass_storage_write(lba,buffer);
    if (active_device < 0) return false;
    AtaDevice& device = devices[active_device];
    if (!select_lba28(device, lba)) return false;
    outb((u16)(device.base + 7u), 0x30);
    if (!wait_not_busy(device, true)) return false;
    for (u32 i = 0; i < 256u; ++i) {
        const u16 value = (u16)buffer[i * 2u] | ((u16)buffer[i * 2u + 1u] << 8);
        outw(device.base, value);
    }
    outb((u16)(device.base + 7u), 0xE7);
    return wait_not_busy(device, false);
}

u32 block_sector_count() {
    if (using_usb) return using_ehci ? usb_ehci_mass_storage_sector_count() : usb_mass_storage_sector_count();
    return active_device < 0 ? 0 : devices[active_device].sectors;
}

const char* block_device_name() {
    if (using_usb) return using_ehci ? "USB EHCI 2.0 BOT" : "USB UHCI BOT";
    if (active_device < 0) return "none";
    return "ATA PIO";
}
