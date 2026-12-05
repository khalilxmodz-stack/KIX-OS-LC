#include "driver.hpp"
#include "console.hpp"
namespace {
const u32 MAX_DRIVERS=16u;
struct Driver {char name[24];char category[12];DriverStartFunction start;bool attempted;bool active;};
Driver drivers[MAX_DRIVERS];u32 count=0;
bool equals(const char* a,const char* b){if(!a||!b)return false;while(*a&&*b){if(*a++!=*b++)return false;}return *a==0&&*b==0;}
void copy_text(char* out,u32 capacity,const char* in){
 if(!capacity)return;u32 i=0;if(in)while(in[i]&&i+1u<capacity){out[i]=in[i];++i;}out[i]=0;
}
}
void driver_manager_init(){for(u32 i=0;i<MAX_DRIVERS;++i)drivers[i]={};count=0;}
bool driver_register(const char* name,const char* category,DriverStartFunction start){
 if(!name||!*name||!start||count>=MAX_DRIVERS)return false;
 for(u32 i=0;i<count;++i)if(equals(drivers[i].name,name))return false;
 Driver& d=drivers[count++];copy_text(d.name,sizeof(d.name),name);copy_text(d.category,sizeof(d.category),category);
 d.start=start;d.attempted=false;d.active=false;return true;
}
void driver_start_all(){
 for(u32 i=0;i<count;++i){Driver& d=drivers[i];if(d.attempted)continue;d.attempted=true;d.active=d.start&&d.start();}
}
void driver_list(){
 console_write_line("DRIVER                 CLASS       STATE");
 for(u32 i=0;i<count;++i){
  const Driver& d=drivers[i];console_write(d.name);u32 n=0;while(d.name[n])++n;while(n++<23u)console_put_char(' ');
  console_write(d.category);n=0;while(d.category[n])++n;while(n++<12u)console_put_char(' ');
  console_write_line(d.active?"ACTIVE":"INACTIVE");
 }
}
