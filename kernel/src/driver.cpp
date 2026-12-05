#include "driver.hpp"
#include "console.hpp"
namespace {
const u32 MAX_DRIVERS=16u;
enum DriverState{DRIVER_REGISTERED=0,DRIVER_PROBING=1,DRIVER_STARTING=2,DRIVER_ACTIVE=3,DRIVER_STOPPING=4,DRIVER_FAILED=5,DRIVER_NO_DEVICE=6};
struct Driver {
    char name[32];
    char category[16];
    DriverProbeFunction probe;
    DriverStartFunction start;
    DriverStopFunction stop;
    DriverState state;
};
Driver drivers[MAX_DRIVERS];
u32 count=0;

bool equals(const char* a,const char* b){
    if(!a||!b)return false;
    while(*a&&*b){if(*a++!=*b++)return false;}
    return *a==0&&*b==0;
}
bool copy_text(char* out,u32 capacity,const char* in){
    if(!capacity||!in)return false;
    u32 length=0;while(in[length])++length;
    if(length>=capacity)return false;
    for(u32 i=0;i<length;++i)out[i]=in[i];
    out[length]=0;return true;
}
const char* state_name(DriverState state){
    switch(state){
        case DRIVER_REGISTERED:return "REGISTERED";
        case DRIVER_PROBING:return "PROBING";
        case DRIVER_STARTING:return "STARTING";
        case DRIVER_ACTIVE:return "ACTIVE";
        case DRIVER_STOPPING:return "STOPPING";
        case DRIVER_FAILED:return "FAILED";
        case DRIVER_NO_DEVICE:return "NO DEVICE";
        default:return "UNKNOWN";
    }
}
i32 find_driver(const char* name){
    if(!name||!*name)return -1;
    for(u32 i=0;i<count;++i)if(equals(drivers[i].name,name))return (i32)i;
    return -1;
}
}
void driver_manager_init(){
    for(u32 i=0;i<MAX_DRIVERS;++i)drivers[i]={};
    count=0;
}
bool driver_register_ex(const char* name,const char* category,DriverProbeFunction probe,
                        DriverStartFunction start,DriverStopFunction stop){
    if(!name||!*name||!start||count>=MAX_DRIVERS)return false;
    for(u32 i=0;i<count;++i)if(equals(drivers[i].name,name))return false;
    Driver candidate={};
    if(!copy_text(candidate.name,sizeof(candidate.name),name))return false;
    if(category&&*category&&!copy_text(candidate.category,sizeof(candidate.category),category))return false;
    candidate.probe=probe;candidate.start=start;candidate.stop=stop;candidate.state=DRIVER_REGISTERED;
    drivers[count++]=candidate;return true;
}
bool driver_register(const char* name,const char* category,DriverStartFunction start){
    return driver_register_ex(name,category,0,start,0);
}
bool driver_start(const char* name){
    const i32 index=find_driver(name);if(index<0)return false;
    Driver& d=drivers[(u32)index];
    if(d.state==DRIVER_ACTIVE)return true;
    if(d.state==DRIVER_PROBING||d.state==DRIVER_STARTING||d.state==DRIVER_STOPPING)return false;
    d.state=DRIVER_PROBING;
    if(d.probe&&!d.probe()){d.state=DRIVER_NO_DEVICE;return false;}
    d.state=DRIVER_STARTING;
    if(!d.start||!d.start()){d.state=DRIVER_FAILED;return false;}
    d.state=DRIVER_ACTIVE;return true;
}
bool driver_stop(const char* name){
    const i32 index=find_driver(name);if(index<0)return false;
    Driver& d=drivers[(u32)index];
    if(d.state!=DRIVER_ACTIVE||!d.stop)return false;
    d.state=DRIVER_STOPPING;
    if(!d.stop()){d.state=DRIVER_FAILED;return false;}
    d.state=DRIVER_REGISTERED;return true;
}
void driver_start_all(){
    for(u32 i=0;i<count;++i)driver_start(drivers[i].name);
}
void driver_list(){
    console_write_line("DRIVER                           CLASS           STATE");
    for(u32 i=0;i<count;++i){
        const Driver& d=drivers[i];console_write(d.name);
        u32 n=0;while(d.name[n])++n;while(n++<32u)console_put_char(' ');
        console_write(d.category);n=0;while(d.category[n])++n;while(n++<16u)console_put_char(' ');
        console_write_line(state_name(d.state));
    }
}
