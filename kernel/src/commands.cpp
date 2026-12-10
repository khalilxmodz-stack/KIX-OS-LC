#ifndef KIX_VERSION
#error "KIX_VERSION must be supplied from VERSION by scripts/build.sh"
#endif
#include "console.hpp"
#include "editor.hpp"
#include "filesystem.hpp"
#include "ac97.hpp"
#include "memory.hpp"
#include "unicode.hpp"
#include "program.hpp"
#include "service.hpp"
#include "driver.hpp"
#include "pci.hpp"
#include "usb_hid.hpp"
#include "kmod.hpp"
#include "paging.hpp"
#include "process.hpp"
#include "resource.hpp"
#include "window.hpp"
#include "auth.hpp"
#include "basic.hpp"
#include "keyboard.hpp"
#include "types.hpp"
namespace {
bool text_equals(const char* a,const char* b){while(*a&&*b){if(*a!=*b)return false;++a;++b;}return *a==0&&*b==0;}
char ascii_lower(char c){return c>='A'&&c<='Z'?(char)(c-'A'+'a'):c;}
bool text_equals_ci(const char* a,const char* b){while(*a&&*b){if(ascii_lower(*a)!=ascii_lower(*b))return false;++a;++b;}return *a==0&&*b==0;}
void write_number(u32 value){
 char digits[11];u32 count=0;if(!value){console_put_char('0');return;}
 while(value&&count<sizeof(digits)){digits[count++]=(char)('0'+value%10u);value/=10u;}
 while(count)console_put_char(digits[--count]);
}
bool parse_number(const char* text,u32* result){
 if(!text||!*text||!result)return false;u32 value=0;
 while(*text){if(*text<'0'||*text>'9')return false;u32 digit=(u32)(*text++-'0');if(value>(0xFFFFFFFFu-digit)/10u)return false;value=value*10u+digit;}
 *result=value;return true;
}
void print_help(){
 console_write_line("KIX OS commands:");
 console_write_line("  help              Show this help");console_write_line("  clear             Clear the console");
 console_write_line("  about             About KIX OS");console_write_line("  version           Show version");console_write_line("  echo TEXT         Print text");
 console_write_line("  cpu               Show CPU target");console_write_line("  mem               Show physical and heap memory");
 console_write_line("  heaptest          Validate heap splitting, coalescing and reclamation");
 console_write_line("  ls [PATH]         List a FAT32 directory");console_write_line("  cd [PATH]         Change directory");
 console_write_line("  pwd               Show current directory");console_write_line("  mkdir NAME        Create a directory");
 console_write_line("  touch NAME        Create an empty file");console_write_line("  cat NAME          Print a text file");
 console_write_line("  rm NAME           Remove a file or empty directory");console_write_line("  nano NAME         Open the isolated Ring 3 Nano editor");
 console_write_line("  asm [FILE.ASM]    Open x86 Assembly Studio");
 console_write_line("  wallpaper         Choose a desktop background");
 console_write_line("  apps              Open the application launcher");
 console_write_line("  appstest          Test launcher Enter, keypad and EN/FR shortcuts");
 console_write_line("  paint             Open Paint Studio (Ring 3)");
 console_write_line("  dosbox            Run DOSBox Lite (8086 .COM compatibility)");
 console_write_line("  sound             Open the PC-speaker Sound Player");
 console_write_line("  wav               Open the AC97 PCM WAV Player");
 console_write_line("  fonttest          Check the Unicode BMP font atlas");
 console_write_line("  games             Open Pac-Man and Tetris (GUI)");
 console_write_line("  basic FILE.BAS    Run a numbered KIX BASIC program");console_write_line("  basicstudio [FILE.BAS]  Edit, save and run BASIC in the GUI");
 console_write_line("  png FILE.PNG      Open a PNG image (or choose from the folder)");
 console_write_line("  run NAME.KX       Run a Ring 3 program; .BAS files use KIX BASIC");
 console_write_line("  mesh              Open the KIX Mesh Studio 3D model editor");
 console_write_line("  cube3d            Start the interactive 3D Lab");
 console_write_line("  gltri             Start the KIXGL software 3D triangle demo");
 console_write_line("  devgames          Open KIXGL DevGames and run/edit KGL 3D games");
 console_write_line("  kixgl             Open KIXGL texture, raycast and collision lab");
 console_write_line("  cppstudio         Open the Ring 3 C/C++ source editor");
 console_write_line("  cc FILE.C         Compile supported C source inside KIX OS");
 console_write_line("  c++ FILE.CPP      Compile supported C++ source inside KIX OS");
 console_write_line("  html FILE.HTML    Open a local HTML page (basic tags, no scripts)");
 console_write_line("  user NAME         Set the local account username");
 console_write_line("  passwd            Set a password (stored as a salted PBKDF2 verifier)");
 console_write_line("  lock              Lock the current terminal session");
 console_write_line("  auth status       Show local account settings");
 console_write_line("  auth boot on/off  Require the password after boot");
 console_write_line("  gameboy ROM.GB     Select and run a Game Boy ROM (DMG / MBC1)");
 console_write_line("  spawn NAME.KX     Create a ready process");
 console_write_line("  runall            Schedule all ready processes");console_write_line("  ps                List processes");console_write_line("  kill PID          Stop a ready process");
 console_write_line("  proctest          Stress process creation, teardown and memory reclamation");
 console_write_line("  restest           Test resource references, stale handles, teardown, faults and preemption");
 console_write_line("  pmmtest           Test physical allocator failure injection and atomic rollback");
 console_write_line("  service list      List registered services");console_write_line("  service start NAME / service stop NAME");
 console_write_line("  uptime            Show uptime service time");
 console_write_line("  mouse stats       Show PS/2 and USB mouse reports, ID, buttons and wheel");
 console_write_line("  mouse test        Test PS/2 wheel/5-button and multiple USB mouse packets");
 console_write_line("  keymap en|fr      Select English QWERTY or French AZERTY input");
 console_write_line("  keymap test       Run keyboard layout translation checks");







 console_write_line("  kmod list         List loaded kernel modules");console_write_line("  kmod load FILE    Load a trusted ELF32 Ring 0 module");console_write_line("  kmod unload NAME  Unload a module");
 console_write_line("  pci               List discovered PCI hardware");
 console_write_line("  drivers           List registered hardware drivers");
 console_write_line("  driver start NAME / driver retry NAME / driver stop NAME / driver recover NAME");
 console_write_line("  mount             Mount FAT32 after storage recovery");
 console_write_line("  umount            Unmount FAT32 before stopping storage");
 console_write_line("  drivertest        Test driver registration, failure rollback and safe removal");
 console_write_line("  taskmgr           Open the Ring 3 Task Manager");console_write_line("  calc              Open the Calculator window");
  console_write_line("  monitor           Open the Ring 3 System Monitor");console_write_line("  files             Open the File Manager window");
  console_write_line("  nano [FILE]       Open the Nano Editor window");
  console_write_line("  apps              Open the application launcher");
  console_write_line("  paint             Open Paint Studio");
  console_write_line("  png [FILE.PNG]    Open a PNG image; press W to set as wallpaper");
  console_write_line("  asm [FILE.ASM]    Edit GNU AS Intel-syntax Assembly");
  console_write_line("  wallpaper         Change built-in or PNG desktop backgrounds");
  console_write_line("  windows           List open application windows");
  console_write_line("  close             Close the focused or topmost window");
  console_write_line("  reboot            Restart the computer");console_write_line("  halt              Halt the CPU");
}
void reboot_system(){console_write_line("Restarting...");for(u32 i=0;i<100000u;++i)asm volatile("pause");asm volatile("outb %0, %1"::"a"((unsigned char)0xFE),"Nd"((unsigned short)0x64));for(;;)asm volatile("cli; hlt");}
void halt_system(){console_write_line("CPU halted.");for(;;)asm volatile("cli; hlt");}
void print_memory(){
 console_write("Total managed pages: ");write_number(memory_total_pages());console_write_line("");
 console_write("Free pages:          ");write_number(memory_free_pages());console_write_line("");
 console_write("Used pages:          ");write_number(memory_used_pages());console_write_line("");
 console_write("Heap reserved bytes: ");write_number(memory_heap_reserved_bytes());console_write_line("");
 console_write("Heap used bytes:     ");write_number(memory_heap_used_bytes());console_write_line("");
 console_write_line("Page size:           4096 bytes");console_write_line("Paging:              enabled (1 GiB supervisor identity map)");
}
void print_file(const char* path){
 static char buffer[8192];u32 length=0;
 if(!filesystem_read_file(path,buffer,sizeof(buffer),&length)){console_write_line("cat: cannot read file (missing, too large, or disk error).");return;}
 console_write(buffer);if(!length||buffer[length-1u]!='\n')console_put_char('\n');
}
void command_kmod(char* args){
 char* action=args;while(*args&&*args!=' ')++args;
 if(*args==' '){*args++='\0';while(*args==' ')++args;}else args=(char*)"";
 if(text_equals(action,"list")||!*action)kmod_list();
 else if(text_equals(action,"load")){if(!*args)console_write_line("Usage: kmod load FILE");else kmod_load(args);}
 else if(text_equals(action,"unload")){if(!*args)console_write_line("Usage: kmod unload NAME");else kmod_unload(args);}
 else console_write_line("Usage: kmod list | load FILE | unload NAME");
}
void command_driver(char* args){
 char* action=args;while(*args&&*args!=' ')++args;
 if(*args==' '){*args++='\0';while(*args==' ')++args;}else args=(char*)"";
 if(text_equals(action,"start")||text_equals(action,"retry")||text_equals(action,"recover")){
  if(!*args){console_write_line("Usage: driver start NAME | driver retry NAME | driver recover NAME");return;}
  const bool recovering=text_equals(action,"recover");
  if(recovering&&text_equals_ci(args,"ATA/USB block storage")&&filesystem_ready()){
   console_write_line("Unmount FAT32 before recovering storage.");return;
  }
  const bool started=recovering?driver_recover(args):driver_start(args);
  if(started){
   console_write_line(recovering?"Driver recovered and restarted.":"Driver is active.");
   if(text_equals_ci(args,"ATA/USB block storage")&&!filesystem_ready()){
    if(filesystem_init()){console_write("FAT32 remounted via ");console_write_line(filesystem_device_name());}
    else console_write_line("Storage driver is active; no mountable FAT32 volume was found.");
   }
  }else console_write_line("Driver start/recovery failed; inspect 'drivers'. Device memory remains protected unless hardware stop is confirmed.");
 }else if(text_equals(action,"stop")){
  if(!*args){console_write_line("Usage: driver stop NAME");return;}
  if(text_equals_ci(args,"ATA/USB block storage")&&filesystem_ready()){
   console_write_line("Unmount FAT32 first with 'umount'.");return;
  }
  if(driver_stop(args))console_write_line("Driver stopped and its owned resources were released.");
  else console_write_line("Driver stop failed; device-visible resources remain owned for a safe retry.");
 }else console_write_line("Usage: driver start NAME | driver retry NAME | driver stop NAME | driver recover NAME");
}
void command_service(char* args){
 char* action=args;while(*args&&*args!=' ')++args;
 if(*args==' '){*args++='\0';while(*args==' ')++args;}else args=(char*)"";
 if(text_equals(action,"list")||!*action)service_list();
 else if(text_equals(action,"start")){if(service_start(args))console_write_line("Service started.");else console_write_line("service: unknown service or start failed.");}
 else if(text_equals(action,"stop")){if(service_stop(args))console_write_line("Service stopped.");else console_write_line("service: unknown, essential, or active service.");}
 else console_write_line("Usage: service list | start NAME | stop NAME");
}
}
void shell_execute(char* line){
 if(!line||!*line)return;char* args=line;while(*args&&*args!=' ')++args;
 if(*args==' '){*args++='\0';while(*args==' ')++args;}
 if(text_equals(line,"mouse")) {
  if(text_equals(args,"stats"))keyboard_mouse_stats();
  else if(text_equals(args,"test")){
   const bool ps2_ok=keyboard_mouse_protocol_self_test();
   const bool usb_ok=usb_hid_mouse_self_test();
   console_write_line(ps2_ok&&usb_ok?"Mouse protocol self-test: PASS":"Mouse protocol self-test: FAIL");
  }else console_write_line("Usage: mouse [stats|test]");
 }
 else if(text_equals(line,"keymap")){
  if(!*args){
   console_write("Keyboard layout: ");
   console_write_line(keyboard_get_layout()==KEYBOARD_LAYOUT_FR?"FR (AZERTY)":"EN (QWERTY)");
  }else if(text_equals_ci(args,"en")){
   keyboard_set_layout(KEYBOARD_LAYOUT_EN);console_write_line("Keyboard layout set to EN (QWERTY).");
  }else if(text_equals_ci(args,"fr")){
   keyboard_set_layout(KEYBOARD_LAYOUT_FR);console_write_line("Keyboard layout set to FR (AZERTY).");
  }else if(text_equals_ci(args,"test")){
   console_write_line(keyboard_layout_self_test()?"Keyboard layout self-test: PASS":"Keyboard layout self-test: FAIL");
  }else console_write_line("Usage: keymap [en|fr|test]");
 }
 else if(text_equals(line,"appstest"))
  console_write_line(window_launcher_key_self_test()?"Apps launcher key self-test: PASS":"Apps launcher key self-test: FAIL");
 else if(text_equals(line,"help"))print_help();
 else if(text_equals(line,"clear"))console_clear();
 else if(text_equals(line,"about")){console_write_line("KIX OS is an independent, lightweight x86 operating system running its own Ring 0 kernel.");console_write_line("The blue translucent terminal is the primary graphical interface.");console_write_line("Made by khalilxmodz.");}
 else if(text_equals(line,"version"))console_write_line("KIX OS " KIX_VERSION " (Ring 3 apps, DOSBox Lite, KIXRaylib, AC97 PCM, Unicode BMP)");
 else if(text_equals(line,"echo"))console_write_line(args);
 else if(text_equals(line,"cpu")){console_write_line("Kernel target: 32-bit x86 protected mode.");console_write_line("Execution: supervisor kernel + isolated Ring 3 processes.");console_write_line("Storage: USB UHCI Bulk-Only / ATA PIO LBA28.");}
 else if(text_equals(line,"mem"))print_memory();
 else if(text_equals(line,"vmtest"))console_write_line(paging_self_test()?"Paging self-test: PASS":"Paging self-test: FAIL");
 else if(text_equals(line,"restest"))console_write_line(resource_self_test()?"Resource manager self-test: PASS":"Resource manager self-test: FAIL");
 else if(text_equals(line,"pmmtest"))console_write_line(memory_self_test()?"PMM fault-injection self-test: PASS":"PMM fault-injection self-test: FAIL");
 else if(text_equals(line,"heaptest"))console_write_line(memory_heap_self_test()?"Heap allocator self-test: PASS":"Heap allocator self-test: FAIL");
 else if(text_equals(line,"fattest"))console_write_line(filesystem_self_test()?"FAT32 self-test: PASS":"FAT32 self-test: FAIL");
 else if(text_equals(line,"fonttest")){
  const bool loaded=unicode_font_active()||unicode_font_load("KIXUNI.KXF");
  console_write_line(loaded&&unicode_font_self_test()?"KIX Unicode BMP font self-test: PASS":"KIX Unicode BMP font self-test: FAIL");
 }
 else if(text_equals(line,"proctest"))console_write_line(process_self_test()?"Process lifecycle self-test: PASS":"Process lifecycle self-test: FAIL");
 else if(text_equals(line,"mount")){if(!driver_start("ATA/USB block storage"))console_write_line("mount: storage driver could not be started.");else if(filesystem_init()){console_write("FAT32 mounted via ");console_write_line(filesystem_device_name());}else console_write_line("mount: no mountable FAT32 volume.");}
 else if(text_equals(line,"umount")){if(!filesystem_ready())console_write_line("umount: no volume mounted.");else{filesystem_unmount();console_write_line("FAT32 unmounted. The storage driver can now be stopped.");}}
 else if(text_equals(line,"ls")){if(!filesystem_ready())console_write_line("ls: no FAT32 volume mounted.");else filesystem_list(args);}
 else if(text_equals(line,"cd")){if(!filesystem_ready())console_write_line("cd: no FAT32 volume mounted.");else if(!filesystem_change_directory(args))console_write_line("cd: directory not found.");}
 else if(text_equals(line,"pwd"))console_write_line(filesystem_current_path());
 else if(text_equals(line,"mkdir")){if(!*args)console_write_line("mkdir: filename required.");else if(filesystem_make_directory(args))console_write_line("Directory created.");else console_write_line("mkdir: failed.");}
 else if(text_equals(line,"touch")){if(!*args)console_write_line("touch: filename required.");else if(filesystem_touch(args))console_write_line("File ready.");else console_write_line("touch: failed.");}
 else if(text_equals(line,"cat")){if(!*args)console_write_line("cat: filename required.");else print_file(args);}
 else if(text_equals(line,"rm")){if(!*args)console_write_line("rm: filename required.");else if(filesystem_remove(args))console_write_line("Removed.");else console_write_line("rm: failed (non-empty directory, missing item, or disk error).");}
 else if(text_equals(line,"nano")){
  if(!filesystem_ready())console_write_line("nano: no FAT32 volume mounted.");
  else if(console_gui_available()){
   const char* filename=*args?args:"UNTITLED.TXT";u32 length=0;bool valid=true;u32 dot=13u;
   while(filename[length]){
    const char ch=filename[length];if(length>=12u){valid=false;break;}
    if(ch=='.'){if(dot!=13u){valid=false;break;}dot=length;}
    else if(!((ch>='A'&&ch<='Z')||(ch>='a'&&ch<='z')||(ch>='0'&&ch<='9')||ch=='_'||ch=='-')){valid=false;break;}
    ++length;
   }
   const u32 base=dot==13u?length:dot,ext=dot==13u?0u:length-dot-1u;
   if(!valid||!length||!base||base>8u||ext>3u||filename[0]=='.'||filename[length-1u]=='.')
    console_write_line("nano: use a root FAT32 8.3 filename.");
   else if(!filesystem_write_file("NANOPATH.TXT",filename,length))
    console_write_line("nano: could not store editor path.");
   else (void)program_run("NANO.KX");
  }else if(*args)editor_run(args);else console_write_line("nano: filename required in VGA text mode.");
 }
 else if(text_equals(line,"apps"))window_open_app(WINDOW_APP_LAUNCHER,"");
 else if(text_equals(line,"asm"))window_open_app(WINDOW_APP_ASSEMBLY_STUDIO,*args?args:"UNTITLED.ASM");
 else if(text_equals(line,"wallpaper"))window_open_app(WINDOW_APP_WALLPAPER_SETTINGS,"");
 else if(text_equals(line,"paint"))program_run("PAINT.KX");
 else if(text_equals(line,"dosbox")||text_equals(line,"dos"))program_run("DOSBOX.KX");
 else if(text_equals(line,"audio")&&text_equals(args,"status")){
  console_write("AC97 PCM: ");console_write_line(ac97_ready()?"ready":"unavailable");
  console_write_line("PC speaker: available as the basic fallback (sound command).");
  console_write_line("HD Audio PCM: not implemented in this build.");
 }
 else if(text_equals(line,"sound")||text_equals(line,"audio"))program_run("SOUND.KX");
 else if(text_equals(line,"wav")||text_equals(line,"wavplayer"))program_run("WAVPLAY.KX");
 else if(text_equals(line,"devgames")||text_equals(line,"kgl"))program_run("KIXGLDG.KX");
 else if(text_equals(line,"kixgl")||text_equals(line,"kixglab"))program_run("KIXGLAB.KX");
 else if(text_equals(line,"cppstudio")||text_equals(line,"cpp"))program_run("CPPEDIT.KX");
  else if(text_equals(line,"cc")||text_equals(line,"c++")){
   u32 n=0;while(args[n])++n;
   bool is_c=n>=3u&&args[n-2u]=='.'&&(args[n-1u]=='c'||args[n-1u]=='C');
   bool is_cpp=n>=5u&&args[n-4u]=='.'&&
               (args[n-3u]=='c'||args[n-3u]=='C')&&
               (args[n-2u]=='p'||args[n-2u]=='P')&&
               (args[n-1u]=='p'||args[n-1u]=='P');
   bool safe=n>0u&&n<=12u;
   for(u32 i=0;i<n;++i){char c=args[i];if(!((c>='A'&&c<='Z')||
      (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='.'||c=='_'||c=='-'))safe=false;}
   if(!safe||!((text_equals(line,"cc")&&is_c)||(text_equals(line,"c++")&&is_cpp)))
    console_write_line("Usage: cc FILE.C | c++ FILE.CPP (root FAT32 8.3 name).");
   else if(!filesystem_write_file("CCINPUT.TXT",args,n))
    console_write_line("Compiler: could not save source selection.");
   else program_run("KIXCC.KX");
  }

 else if(text_equals(line,"games"))window_open_app(WINDOW_APP_GAMES,"");
 else if(text_equals(line,"basicstudio")||text_equals(line,"basicedit")){
   if(!filesystem_ready())console_write_line("basicstudio: mount a FAT32 volume first.");
   else{
    const char* filename=*args?args:"DEMO.BAS";u32 n=0,dot=13u;bool valid=true;
    while(filename[n]){
     char c=filename[n];if(n>=12u){valid=false;break;}
     if(c=='.'){if(dot!=13u)valid=false;dot=n;}
     else if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'))valid=false;
     if(!valid)break;++n;
    }
    if(!valid||!n||dot==13u||dot==0u||dot>8u||n-dot-1u!=3u||
       ascii_lower(filename[dot+1u])!='b'||ascii_lower(filename[dot+2u])!='a'||ascii_lower(filename[dot+3u])!='s')
     console_write_line("Usage: basicstudio [FILE.BAS] (FAT32 8.3 filename).");
    else if(!filesystem_write_file("BASPATH.TXT",filename,n))console_write_line("basicstudio: could not store filename.");
    else program_run("BASICST.KX");
   }
  }
 else if(text_equals(line,"basic"))basic_run(args);
 else if(text_equals(line,"png")||text_equals(line,"image")||text_equals(line,"viewer"))window_open_app(WINDOW_APP_PNG_VIEWER,args);
 else if(text_equals(line,"taskmgr")||text_equals(line,"taskman"))program_run("TASKMGR.KX");
 else if(text_equals(line,"calc")||text_equals(line,"calculator"))program_run("CALC.KX");
 else if(text_equals(line,"monitor")||text_equals(line,"sysmon"))program_run("SYSMON.KX");
 else if(text_equals(line,"files")||text_equals(line,"fileman")||text_equals(line,"fm"))program_run("FILES.KX");
 else if(text_equals(line,"user")){if(auth_set_username(args))console_write_line("Username saved.");}
 else if(text_equals(line,"passwd"))(void)auth_set_password_interactive();
 else if(text_equals(line,"lock"))(void)auth_lock();
 else if(text_equals(line,"auth")){
  char* action=args;while(*args&&*args!=' ')++args;if(*args==' '){*args++='\0';while(*args==' ')++args;}
  if(text_equals(action,"status")){console_write("Account: ");console_write_line(auth_username());console_write("Password: ");console_write_line(auth_password_configured()?"configured":"not set");console_write("Boot lock: ");console_write_line(auth_boot_lock_enabled()?"enabled":"disabled");}
  else if(text_equals(action,"boot")&&text_equals(args,"on")){if(auth_set_boot_lock(true))console_write_line("Boot password required on next start.");}
  else if(text_equals(action,"boot")&&text_equals(args,"off")){if(auth_set_boot_lock(false))console_write_line("Boot password disabled.");}
  else console_write_line("Usage: auth status | auth boot on | auth boot off");
 }
 else if(text_equals(line,"windows"))window_list();
 else if(text_equals(line,"close")){if(!window_close_top())console_write_line("Window Manager: no open windows.");}
 else if(text_equals(line,"run")){
  if(!*args)console_write_line("run: filename required (example: HELLO.KX or DEMO.BAS).");
  else{
   u32 n=0;while(args[n])++n;
   if(n>=4u&&args[n-4u]=='.'&&ascii_lower(args[n-3u])=='b'&&
      ascii_lower(args[n-2u])=='a'&&ascii_lower(args[n-1u])=='s')basic_run(args);
   else program_run(args);
  }
 }
 else if(text_equals(line,"mesh")||text_equals(line,"model3d"))program_run("MODEL3D.KX");
 else if(text_equals(line,"cube3d")||text_equals(line,"3d"))program_run("CUBE3D.KX");
 else if(text_equals(line,"gltri")||text_equals(line,"triangle3d"))program_run("GLTRI.KX");
 else if(text_equals(line,"html")){if(!filesystem_ready())console_write_line("html: mount a FAT32 volume first.");else if(window_open_app(WINDOW_APP_HTML_VIEWER,args))console_write_line("HTML Viewer opened. Up/Down scroll; R reloads; Escape returns to the shell.");}
 else if(text_equals(line,"gameboy")||text_equals(line,"gb")){
  if(!filesystem_ready())console_write_line("gameboy: mount a FAT32 volume first.");
  else if(!*args){
   if(window_open_app(WINDOW_APP_FILE_MANAGER,"GAMEBOY"))
    console_write_line("KixBoy: select a .GB ROM in the File Manager, then press Enter.");
  }else{
   const char* rom=args;u32 length=0;bool safe=true;
   while(rom[length]){
    const char value=rom[length];
    if(length>=12u||!((value>='A'&&value<='Z')||(value>='a'&&value<='z')||(value>='0'&&value<='9')||value=='.'||value=='_'||value=='-')){safe=false;break;}
    ++length;
   }
   if(!safe||length<4u)console_write_line("gameboy: choose a root FAT32 8.3 filename ending in .GB.");
   else if(ascii_lower(rom[length-3u])!='.'||ascii_lower(rom[length-2u])!='g'||ascii_lower(rom[length-1u])!='b')
    console_write_line("gameboy: .GBA is not supported. KixBoy runs classic Game Boy .GB ROMs only.");
   else if(!filesystem_file_exists(rom))console_write_line("gameboy: selected ROM file was not found on the mounted FAT32 volume.");
   else if(!filesystem_write_file("GBROM.TXT",rom,length))console_write_line("gameboy: could not save ROM selection; check FAT32.");
   else program_run("KIXBOY.KX");
  }
 }
 else if(text_equals(line,"spawn")){if(!*args)console_write_line("spawn: filename required.");else{u32 pid=program_spawn(args);if(pid){console_write("Process created, PID ");write_number(pid);console_write_line(" (READY).");}}}
 else if(text_equals(line,"runall"))program_run_all();
 else if(text_equals(line,"ps"))program_list();
 else if(text_equals(line,"kill")){u32 pid=0;if(!parse_number(args,&pid))console_write_line("kill: numeric PID required.");else if(program_kill(pid))console_write_line("Process stopped.");else console_write_line("kill: process not found or cannot be stopped.");}
 else if(text_equals(line,"service"))command_service(args);
 else if(text_equals(line,"kmod"))command_kmod(args);
 else if(text_equals(line,"uptime")){console_write("Uptime service: ");write_number(service_uptime_seconds());console_write_line(" seconds.");}

 else if(text_equals(line,"drivers"))driver_list();
 else if(text_equals(line,"drivertest"))console_write_line(driver_self_test()?"Driver framework self-test: PASS":"Driver framework self-test: FAIL");
 else if(text_equals(line,"driver"))command_driver(args);
 else if(text_equals(line,"usb")) {
  if(text_equals(args,"list")||!*args)usb_hid_list();
  else if(text_equals(args,"stats"))usb_hid_stats();
  else if(text_equals(args,"mouse")) {
   i32 dx=0,dy=0;u8 buttons=0;usb_hid_mouse_read(&dx,&dy,&buttons);
   console_write("Mouse delta X=");write_number((u32)(dx<0?-dx:dx));
   console_write(dx<0?"-":" ");console_write(" Y=");
   write_number((u32)(dy<0?-dy:dy));console_write(dy<0?"-":" ");
   console_write(" buttons=");write_number(buttons);console_write_line("");
  } else console_write_line("Usage: usb list | usb mouse");
 }
 else if(text_equals(line,"pci"))pci_list();
 else if(text_equals(line,"reboot"))reboot_system();
 else if(text_equals(line,"halt"))halt_system();
 else{console_write("Unknown command: ");console_write_line(line);console_write_line("Type 'help' to see available commands.");}
}
