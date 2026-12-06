#include "driver.hpp"
#include "console.hpp"
#include "resource.hpp"

namespace {
const u32 MAX_DRIVERS=16u;
const u32 DRIVER_RESOURCE_OWNER=0xFFFFFFFDu;
enum DriverState{
    DRIVER_REGISTERED=0,DRIVER_PROBING=1,DRIVER_STARTING=2,
    DRIVER_ACTIVE=3,DRIVER_STOPPING=4,DRIVER_FAILED=5,DRIVER_NO_DEVICE=6
};
struct Driver {
    bool registered;
    bool started;
    char name[32];
    char category[16];
    DriverProbeFunction probe;
    DriverStartFunction start;
    DriverStopFunction stop;
    ResourceHandle resource;
    DriverState state;
};
Driver drivers[MAX_DRIVERS];
u32 count=0;

u32 irq_save(){u32 flags;asm volatile("pushfl; popl %0; cli":"=r"(flags)::"memory","cc");return flags;}
void irq_restore(u32 flags){asm volatile("pushl %0; popfl"::"r"(flags):"memory","cc");}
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
    for(u32 i=0;i<MAX_DRIVERS;++i)
        if(drivers[i].registered&&equals(drivers[i].name,name))return (i32)i;
    return -1;
}
bool driver_resource_destroy(u32 owner,void* raw,u32 size){
    if(owner!=DRIVER_RESOURCE_OWNER||!raw||size!=sizeof(Driver))return false;
    Driver* driver=(Driver*)raw;
    if(!driver->registered)return false;
    if(!driver->started)return true;
    if(!driver->stop||!driver->stop())return false;
    driver->started=false;
    return true;
}

u32 probe_calls=0,start_calls=0,stop_calls=0,stop_failures=0;
bool fake_start_success=true;
bool fake_probe(){++probe_calls;return true;}
bool fake_probe_failure(){++probe_calls;return false;}
bool fake_start(){++start_calls;return fake_start_success;}
bool fake_stop(){
    ++stop_calls;
    if(stop_failures){--stop_failures;return false;}
    return true;
}
}

void driver_manager_init(){
    const u32 flags=irq_save();
    if(!count){
        for(u32 i=0;i<MAX_DRIVERS;++i)drivers[i]={};
        count=0;
    }
    irq_restore(flags);
}

bool driver_register_ex(const char* name,const char* category,DriverProbeFunction probe,
                        DriverStartFunction start,DriverStopFunction stop){
    if(!name||!*name||!start)return false;
    Driver candidate={};
    if(!copy_text(candidate.name,sizeof(candidate.name),name))return false;
    if(category&&*category&&!copy_text(candidate.category,sizeof(candidate.category),category))return false;
    candidate.probe=probe;candidate.start=start;candidate.stop=stop;
    candidate.state=DRIVER_REGISTERED;candidate.registered=true;
    const u32 flags=irq_save();
    if(count>=MAX_DRIVERS||find_driver(name)>=0){irq_restore(flags);return false;}
    u32 slot=MAX_DRIVERS;
    for(u32 i=0;i<MAX_DRIVERS;++i)if(!drivers[i].registered){slot=i;break;}
    if(slot==MAX_DRIVERS){irq_restore(flags);return false;}
    drivers[slot]=candidate;++count;
    irq_restore(flags);return true;
}
bool driver_register(const char* name,const char* category,DriverStartFunction start){
    return driver_register_ex(name,category,0,start,0);
}

bool driver_unregister(const char* name){
    const i32 index=find_driver(name);if(index<0)return false;
    const u32 flags=irq_save();
    Driver& driver=drivers[(u32)index];
    if(!driver.registered||driver.resource||driver.started||
       driver.state==DRIVER_PROBING||driver.state==DRIVER_STARTING||
       driver.state==DRIVER_STOPPING||driver.state==DRIVER_ACTIVE){
        irq_restore(flags);return false;
    }
    driver={};if(count)--count;
    irq_restore(flags);return true;
}

bool driver_start(const char* name){
    const i32 index=find_driver(name);if(index<0)return false;
    Driver& driver=drivers[(u32)index];
    DriverProbeFunction probe=0;DriverStartFunction start=0;
    {
        const u32 flags=irq_save();
        if(!driver.registered){irq_restore(flags);return false;}
        if(driver.state==DRIVER_ACTIVE){irq_restore(flags);return true;}
        if(driver.resource||driver.state==DRIVER_PROBING||
           driver.state==DRIVER_STARTING||driver.state==DRIVER_STOPPING){
            irq_restore(flags);return false;
        }
        driver.state=DRIVER_PROBING;probe=driver.probe;start=driver.start;
        irq_restore(flags);
    }
    if(probe&&!probe()){
        const u32 flags=irq_save();
        if(driver.state==DRIVER_PROBING)driver.state=DRIVER_NO_DEVICE;
        irq_restore(flags);return false;
    }
    {
        const u32 flags=irq_save();
        if(driver.state!=DRIVER_PROBING){irq_restore(flags);return false;}
        driver.state=DRIVER_STARTING;
        irq_restore(flags);
    }
    const ResourceHandle object=resource_create(DRIVER_RESOURCE_OWNER,RESOURCE_TYPE_DRIVER,
                                                 &driver,sizeof(driver),driver_resource_destroy);
    if(!object){
        const u32 flags=irq_save();driver.state=DRIVER_FAILED;irq_restore(flags);
        return false;
    }
    {
        const u32 flags=irq_save();driver.resource=object;irq_restore(flags);
    }
    const bool started=start&&start();
    if(!started){
        {
            const u32 flags=irq_save();
            // If a stop callback exists, use it as the rollback hook for a
            // partially initialized device. Keep the Resource Object alive
            // when rollback fails so cleanup can be retried safely.
            driver.started=driver.stop!=0;
            driver.state=DRIVER_FAILED;
            irq_restore(flags);
        }
        if(resource_release(object,DRIVER_RESOURCE_OWNER)){
            const u32 flags=irq_save();
            if(driver.resource==object)driver.resource=0;
            driver.started=false;driver.state=DRIVER_FAILED;
            irq_restore(flags);
        }
        return false;
    }
    {
        const u32 flags=irq_save();
        driver.started=true;driver.state=DRIVER_ACTIVE;
        irq_restore(flags);
    }
    return true;
}

bool driver_stop(const char* name){
    const i32 index=find_driver(name);if(index<0)return false;
    Driver& driver=drivers[(u32)index];
    ResourceHandle object=0;
    {
        const u32 flags=irq_save();
        if(!driver.registered||!driver.resource||!driver.started||!driver.stop||
           driver.state==DRIVER_PROBING||driver.state==DRIVER_STARTING||
           driver.state==DRIVER_STOPPING){
            irq_restore(flags);return false;
        }
        object=driver.resource;driver.state=DRIVER_STOPPING;
        irq_restore(flags);
    }
    const bool released=resource_release(object,DRIVER_RESOURCE_OWNER);
    const u32 flags=irq_save();
    if(released){
        driver.resource=0;driver.started=false;driver.state=DRIVER_REGISTERED;
    }else driver.state=DRIVER_FAILED;
    irq_restore(flags);return released;
}

void driver_start_all(){
    for(u32 i=0;i<MAX_DRIVERS;++i){
        if(!drivers[i].registered)continue;
        char name[32];copy_text(name,sizeof(name),drivers[i].name);
        (void)driver_start(name);
    }
}
void driver_list(){
    console_write_line("DRIVER                           CLASS           STATE");
    for(u32 i=0;i<MAX_DRIVERS;++i){
        const Driver& d=drivers[i];if(!d.registered)continue;
        console_write(d.name);
        u32 n=0;while(d.name[n])++n;while(n++<32u)console_put_char(' ');
        console_write(d.category);n=0;while(d.category[n])++n;while(n++<16u)console_put_char(' ');
        console_write_line(state_name(d.state));
    }
}

bool driver_self_test(){
    if(find_driver("KIX TEST DRIVER")>=0||find_driver("KIX TEST FAIL")>=0||
       find_driver("KIX TEST NODEVICE")>=0)return false;
    const u32 baseline=resource_active_count();
    probe_calls=start_calls=stop_calls=stop_failures=0;fake_start_success=true;
    if(!driver_register_ex("KIX TEST DRIVER","test",fake_probe,fake_start,fake_stop)||
       driver_register_ex("KIX TEST DRIVER","test",fake_probe,fake_start,fake_stop))return false;
    if(!driver_start("KIX TEST DRIVER")||resource_active_count()!=baseline+1u||
       probe_calls!=1u||start_calls!=1u)return false;
    if(!driver_start("KIX TEST DRIVER")||probe_calls!=1u||start_calls!=1u)return false;
    stop_failures=1u;
    if(driver_stop("KIX TEST DRIVER")||resource_active_count()!=baseline+1u||
       !driver_stop("KIX TEST DRIVER")||resource_active_count()!=baseline||
       stop_calls!=2u)return false;
    if(!driver_unregister("KIX TEST DRIVER"))return false;

    fake_start_success=false;stop_failures=1u;
    const u32 rollback_stops_before=stop_calls;
    if(!driver_register_ex("KIX TEST FAIL","test",fake_probe,fake_start,fake_stop))return false;
    if(driver_start("KIX TEST FAIL")||resource_active_count()!=baseline+1u||
       driver_unregister("KIX TEST FAIL"))return false;
    if(!driver_stop("KIX TEST FAIL")||resource_active_count()!=baseline||
       stop_calls!=rollback_stops_before+2u||!driver_unregister("KIX TEST FAIL"))return false;

    if(!driver_register_ex("KIX TEST NODEVICE","test",fake_probe_failure,fake_start,fake_stop))return false;
    if(driver_start("KIX TEST NODEVICE")||resource_active_count()!=baseline||
       !driver_unregister("KIX TEST NODEVICE"))return false;
    fake_start_success=true;stop_failures=0;
    return resource_active_count()==baseline;
}
