#ifndef KIX_VERSION
#error "KIX_VERSION must be supplied from VERSION by scripts/build.sh"
#endif
#include "console.hpp"
#include "filesystem.hpp"
#include "memory.hpp"
#include "shell.hpp"
#include "types.hpp"
#include "arch.hpp"
#include "paging.hpp"
#include "process.hpp"
#include "service.hpp"
#include "resource.hpp"
#include "driver.hpp"
#include "window.hpp"
#include "auth.hpp"
#include "unicode.hpp"
#include "keyboard.hpp"
static const u32 MULTIBOOT_BOOTLOADER_MAGIC=0x2BADB002u;
extern "C" void kernel_main(u32 boot_magic,u32 multiboot_info){
 console_init();
 memory_init(multiboot_info);
 if(!memory_is_ready()){
  console_write_line("FATAL: bootloader reported insufficient usable physical memory.");
  for(;;)asm volatile("cli; hlt");
 }
 resource_manager_init();
 arch_init();
 if(!paging_init()){
  console_write_line("Paging: initialization failed.");
  for(;;)asm volatile("cli; hlt");
 }
 console_enable_framebuffer(multiboot_info);
 window_manager_init();
 const bool ps2_mouse_ready=keyboard_init();
 console_write_line(ps2_mouse_ready?
  "PS/2 mouse: polling enabled.":
  "PS/2 mouse: unavailable; USB HID mouse remains supported.");
 console_write_line("KIX OS " KIX_VERSION " - Ring 3 / Unicode / AC97 PCM");
 console_write_line("Offline-first lightweight x86 operating system");
 console_write_line("----------------------------------------------");
 if(boot_magic!=MULTIBOOT_BOOTLOADER_MAGIC)console_write_line("Warning: unexpected Multiboot boot magic.");
 else console_write_line("Boot protocol: Multiboot 1 verified.");
 console_write_line("Physical memory manager: initialized.");
 console_write_line("GDT/TSS/IDT: initialized; Ring 3 selectors ready.");
 console_write_line("Paging: enabled; supervisor-only kernel mappings active.");
 process_manager_init();service_manager_init();
 console_write_line("Process manager: ready (16 slots, round-robin, Ring 3).");
 console_write_line("Service manager: ready (callback-based services).");
 console_write_line("Timer: PIT at approximately 100 Hz.");
 arch_enable_interrupts();
 storage_driver_init();

 console_write_line("Console: framebuffer GUI with VGA text fallback");
 console_write_line("Keyboard and mouse: PS/2 keyboard/mouse, USB HID keyboard/mouse");
 if(filesystem_init()){
  console_write("FAT32: mounted via ");console_write_line(filesystem_device_name());
  u32 unicode_font_bytes=0;
  if(filesystem_file_size("KIXUNI.KXF",&unicode_font_bytes))
   console_write_line("KIX_UNICODE_FONT_AVAILABLE: KIXUNI.KXF found; lazy loading enabled.");
  else console_write_line("Unicode font: optional KIXUNI.KXF is missing; Basic Latin fallback active.");
 }else{
  console_write_line("FAT32: no supported USB UHCI or ATA volume found.");
  console_write_line("Check USB controller type and FAT32 disk image.");
 }
 auth_init();
 if(auth_boot_lock_enabled()){console_write_line("KIX account lock: password required.");(void)auth_boot_unlock();}
 console_write_line("Terminal is the primary KIX OS interface; built-in application windows are available.");
 console_write_line("Type 'help' to begin.");console_write_line("");
 shell_run();
 for(;;)asm volatile("cli; hlt");
}
