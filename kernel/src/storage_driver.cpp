#include "driver.hpp"
#include "block.hpp"
#include "pci.hpp"
#include "console.hpp"
#include "ac97.hpp"

bool usb_xhci_probe();
bool usb_xhci_start();
bool usb_xhci_stop();

namespace {
bool storage_driver_start(){return block_init();}
bool storage_driver_stop(){return block_shutdown();}
}

void storage_driver_init(){
    pci_init();
    driver_manager_init();
    ac97_init();
    if(!driver_register_ex("USB xHCI capability discovery","usb",usb_xhci_probe,
                           usb_xhci_start,usb_xhci_stop)){
        console_write_line("USB xHCI: driver registration failed.");
    }
    console_write("PCI: ");
    const u32 devices=pci_device_count();
    char digits[11];u32 count=0,value=devices;
    if(!value)console_put_char('0');
    else{while(value&&count<sizeof(digits)){digits[count++]=(char)('0'+value%10u);value/=10u;}while(count)console_put_char(digits[--count]);}
    console_write_line(" devices enumerated.");
    if(!driver_register_ex("ATA/USB block storage","storage",0,
                           storage_driver_start,storage_driver_stop)){
        console_write_line("Storage driver: registration failed.");
        return;
    }
    driver_start_all();
    if(block_sector_count()){
        console_write("Storage driver: ");
        console_write_line(block_device_name());
    }else console_write_line("Storage driver: no supported local storage device.");
}
