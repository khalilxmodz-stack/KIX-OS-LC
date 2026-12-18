#include "driver.hpp"
#include "console.hpp"
#include "resource.hpp"
#include "memory.hpp"
#include "paging.hpp"

namespace {
const u32 MAX_DRIVERS=16u,MAX_DRIVER_RESOURCES=64u;
const u32 DRIVER_RESOURCE_OWNER=0xFFFFFFFDu;
// Process handles encode slots 1..16 in the low byte. Driver child-owner
// tokens use 0x21..0x30, a disjoint namespace that can never alias a process.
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
    u32 owner;
    DriverState state;
};
struct DriverOwnedResource {
    bool used,active;
    ResourceHandle object;
    u32 owner;
    u32 type,base,size;
};
Driver drivers[MAX_DRIVERS];
DriverOwnedResource owned_resources[MAX_DRIVER_RESOURCES];
u32 count=0;
u32 active_driver_owner=0;

u32 irq_save(){u32 flags;asm volatile("pushfl; popl %0; cli":"=r"(flags)::"memory","cc");return flags;}
void irq_restore(u32 flags){asm volatile("pushl %0; popfl"::"r"(flags):"memory","cc");}
bool equals(const char* a,const char* b){
    if(!a||!b)return false;
    while(*a&&*b){
        char x=*a++,y=*b++;
        if(x>='A'&&x<='Z')x=(char)(x-'A'+'a');
        if(y>='A'&&y<='Z')y=(char)(y-'A'+'a');
        if(x!=y)return false;
    }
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
bool owned_resource_destroy(u32 owner,void* raw,u32 size){
    if(!raw||size!=sizeof(DriverOwnedResource))return false;
    DriverOwnedResource* resource=(DriverOwnedResource*)raw;
    if(!resource->used||resource->owner!=owner)return false;
    if(resource->active){
        if(resource->type==RESOURCE_TYPE_DRIVER_DMA){
            if(!pmm_free_pages(resource->base,resource->size))return false;
        }else if(resource->type==RESOURCE_TYPE_DRIVER_MMIO){
            if(!paging_unmap_mmio(resource->base,resource->size))return false;
        }else return false;
    }
    *resource={};return true;
}
ResourceHandle reserve_owned_resource(u32 owner,u32 type,DriverOwnedResource** output){
    if(!owner||!output)return 0;
    DriverOwnedResource* selected=0;
    {
        const u32 flags=irq_save();
        for(u32 i=0;i<MAX_DRIVER_RESOURCES;++i)if(!owned_resources[i].used){
            selected=&owned_resources[i];*selected={};
            selected->used=true;selected->owner=owner;selected->type=type;break;
        }
        irq_restore(flags);
    }
    if(!selected)return 0;
    const ResourceHandle object=resource_create(owner,type,selected,sizeof(*selected),owned_resource_destroy);
    if(!object){
        const u32 flags=irq_save();*selected={};irq_restore(flags);return 0;
    }
    const u32 flags=irq_save();selected->object=object;irq_restore(flags);
    *output=selected;return object;
}
DriverOwnedResource* find_owned_resource(u32 owner,u32 type,u32 base,u32 size){
    for(u32 i=0;i<MAX_DRIVER_RESOURCES;++i){
        DriverOwnedResource& resource=owned_resources[i];
        if(resource.used&&resource.active&&resource.owner==owner&&resource.type==type&&
           resource.base==base&&resource.size==size)return &resource;
    }
    return 0;
}
bool invoke_stop(Driver& driver,u32 owner){
    if(!driver.stop)return false;
    const u32 previous_owner=active_driver_owner;
    active_driver_owner=owner;
    const bool stopped=driver.stop();
    active_driver_owner=previous_owner;
    return stopped;
}
bool cleanup_driver_instance(Driver& driver,ResourceHandle object){
    if(!object)return true;
    if(driver.started){
        if(!invoke_stop(driver,driver.owner))return false;
        const u32 flags=irq_save();driver.started=false;irq_restore(flags);
    }
    // Children are newer than their driver root and are destroyed newest first.
    if(!resource_release_owner(driver.owner))return false;
    if(!resource_release(object,DRIVER_RESOURCE_OWNER))return false;
    driver.resource=0;return true;
}
bool driver_has_owned_resources(u32 owner){
    for(u32 i=0;i<MAX_DRIVER_RESOURCES;++i)
        if(owned_resources[i].used&&owned_resources[i].owner==owner)return true;
    return false;
}
bool driver_resource_destroy(u32 owner,void* raw,u32 size){
    if(owner!=DRIVER_RESOURCE_OWNER||!raw||size!=sizeof(Driver))return false;
    Driver* driver=(Driver*)raw;
    // A root object cannot disappear while any DMA/MMIO child is still owned.
    return driver->registered&&!driver->started&&!driver_has_owned_resources(driver->owner);
}

u32 probe_calls=0,start_calls=0,stop_calls=0,stop_failures=0;
bool fake_start_success=true;
u32 fake_dma=0,fake_mmio=0;
bool fake_probe(){++probe_calls;return true;}
bool fake_probe_failure(){++probe_calls;return false;}
bool fake_start(){
    ++start_calls;
    fake_dma=driver_resource_alloc_pages(2u);
    if(!fake_dma)return false;
    if(!driver_resource_map_mmio(0xFEC00000u,0x1000u,&fake_mmio))return false;
    return fake_start_success;
}
bool fake_stop(){
    ++stop_calls;
    if(stop_failures){--stop_failures;return false;}
    return true;
}
bool driver_test_fail(const char* stage){
    console_write("DRIVERTEST_DETAIL: ");console_write_line(stage);return false;
}
}

void driver_manager_init(){
    const u32 flags=irq_save();
    if(!count){
        for(u32 i=0;i<MAX_DRIVERS;++i)drivers[i]={};
        for(u32 i=0;i<MAX_DRIVER_RESOURCES;++i)owned_resources[i]={};
        count=0;active_driver_owner=0;
    }
    irq_restore(flags);
}

u32 driver_resource_alloc_pages(u32 pages){
    const ResourceHandle owner=active_driver_owner;
    if(!owner||!pages)return 0;
    DriverOwnedResource* resource=0;
    const ResourceHandle object=reserve_owned_resource(owner,RESOURCE_TYPE_DRIVER_DMA,&resource);
    if(!object)return 0;
    const u32 address=pmm_alloc_pages(pages);
    if(!address){(void)resource_release(object,owner);return 0;}
    const u32 flags=irq_save();
    resource->base=address;resource->size=pages;resource->active=true;
    irq_restore(flags);return address;
}
bool driver_resource_free_pages(u32 address,u32 pages){
    const ResourceHandle owner=active_driver_owner;
    if(!owner)return false;
    DriverOwnedResource* resource=find_owned_resource(owner,RESOURCE_TYPE_DRIVER_DMA,address,pages);
    return resource&&resource->object&&resource_release(resource->object,owner);
}
bool driver_resource_map_mmio(u32 physical,u32 length,u32* virtual_address){
    const ResourceHandle owner=active_driver_owner;
    if(!owner||!length||!virtual_address)return false;
    DriverOwnedResource* resource=0;
    const ResourceHandle object=reserve_owned_resource(owner,RESOURCE_TYPE_DRIVER_MMIO,&resource);
    if(!object)return false;
    u32 address=0;
    if(!paging_map_mmio(physical,length,&address)){
        (void)resource_release(object,owner);return false;
    }
    const u32 flags=irq_save();
    resource->base=address;resource->size=length;resource->active=true;
    irq_restore(flags);*virtual_address=address;return true;
}
bool driver_resource_unmap_mmio(u32 virtual_address,u32 length){
    const ResourceHandle owner=active_driver_owner;
    if(!owner)return false;
    DriverOwnedResource* resource=find_owned_resource(owner,RESOURCE_TYPE_DRIVER_MMIO,virtual_address,length);
    return resource&&resource->object&&resource_release(resource->object,owner);
}

bool driver_register_ex(const char* name,const char* category,DriverProbeFunction probe,
                        DriverStartFunction start,DriverStopFunction stop){
    if(!name||!*name||!start||!stop)return false;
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
    candidate.owner=0xFFFFFF20u|(slot+1u);
    drivers[slot]=candidate;++count;
    irq_restore(flags);return true;
}
bool driver_register(const char* name,const char* category,DriverStartFunction start){
    (void)name;(void)category;(void)start;
    return false;
}
bool driver_unregister(const char* name){
    const i32 index=find_driver(name);if(index<0)return false;
    const u32 flags=irq_save();Driver& driver=drivers[(u32)index];
    if(!driver.registered||driver.resource||driver.started||
       driver.state==DRIVER_PROBING||driver.state==DRIVER_STARTING||
       driver.state==DRIVER_STOPPING||driver.state==DRIVER_ACTIVE){
        irq_restore(flags);return false;
    }
    driver={};if(count)--count;irq_restore(flags);return true;
}
bool driver_start(const char* name){
    const i32 index=find_driver(name);if(index<0)return false;
    Driver& driver=drivers[(u32)index];DriverProbeFunction probe=0;DriverStartFunction start=0;
    ResourceHandle previous=0;
    {
        const u32 flags=irq_save();
        if(!driver.registered){irq_restore(flags);return false;}
        if(driver.state==DRIVER_ACTIVE){irq_restore(flags);return true;}
        if(driver.state==DRIVER_PROBING||driver.state==DRIVER_STARTING||driver.state==DRIVER_STOPPING){
            irq_restore(flags);return false;
        }
        previous=driver.resource;if(previous)driver.state=DRIVER_STOPPING;
        irq_restore(flags);
    }
    if(previous&&!cleanup_driver_instance(driver,previous)){
        const u32 flags=irq_save();driver.state=DRIVER_FAILED;irq_restore(flags);return false;
    }
    {
        const u32 flags=irq_save();driver.state=DRIVER_PROBING;probe=driver.probe;start=driver.start;irq_restore(flags);
    }
    if(probe&&!probe()){
        const u32 flags=irq_save();if(driver.state==DRIVER_PROBING)driver.state=DRIVER_NO_DEVICE;irq_restore(flags);return false;
    }
    {
        const u32 flags=irq_save();if(driver.state!=DRIVER_PROBING){irq_restore(flags);return false;}
        driver.state=DRIVER_STARTING;irq_restore(flags);
    }
    const ResourceHandle object=resource_create(DRIVER_RESOURCE_OWNER,RESOURCE_TYPE_DRIVER,
                                                 &driver,sizeof(driver),driver_resource_destroy);
    if(!object){const u32 flags=irq_save();driver.state=DRIVER_FAILED;irq_restore(flags);return false;}
    {
        const u32 flags=irq_save();driver.resource=object;driver.started=false;irq_restore(flags);
    }
    const u32 previous_owner=active_driver_owner;
    active_driver_owner=driver.owner;const bool started=start&&start();active_driver_owner=previous_owner;
    if(!started){
        // Never free device-visible memory when a failed driver has no safe stop hook.
        driver.started=driver.stop!=0||driver_has_owned_resources(driver.owner);
        (void)cleanup_driver_instance(driver,object);
        const u32 flags=irq_save();driver.state=DRIVER_FAILED;irq_restore(flags);return false;
    }
    {
        const u32 flags=irq_save();driver.started=true;driver.state=DRIVER_ACTIVE;irq_restore(flags);
    }
    return true;
}
bool driver_stop(const char* name){
    const i32 index=find_driver(name);if(index<0)return false;
    Driver& driver=drivers[(u32)index];ResourceHandle object=0;
    {
        const u32 flags=irq_save();
        if(!driver.registered||driver.state==DRIVER_PROBING||
           driver.state==DRIVER_STARTING||driver.state==DRIVER_STOPPING){
            irq_restore(flags);return false;
        }
        object=driver.resource;
        if(!object){
            const bool clean=!driver.started&&!driver_has_owned_resources(driver.owner);
            if(clean)driver.state=DRIVER_REGISTERED;
            irq_restore(flags);return clean;
        }
        if(!driver.stop){irq_restore(flags);return false;}
        driver.state=DRIVER_STOPPING;irq_restore(flags);
    }
    const bool released=cleanup_driver_instance(driver,object);
    const u32 flags=irq_save();driver.state=released?DRIVER_REGISTERED:DRIVER_FAILED;irq_restore(flags);
    return released;
}
bool driver_recover(const char* name){
    const i32 index=find_driver(name);if(index<0)return false;
    Driver& driver=drivers[(u32)index];
    const u32 flags=irq_save();
    if(!driver.registered||driver.state==DRIVER_PROBING||
       driver.state==DRIVER_STARTING||driver.state==DRIVER_STOPPING){
        irq_restore(flags);return false;
    }
    const bool needs_cleanup=driver.resource||driver.started||driver_has_owned_resources(driver.owner);
    irq_restore(flags);
    if(needs_cleanup&&!driver_stop(name))return false;
    return driver_start(name);
}
void driver_start_all(){
    for(u32 i=0;i<MAX_DRIVERS;++i){
        if(!drivers[i].registered)continue;char name[32];copy_text(name,sizeof(name),drivers[i].name);(void)driver_start(name);
    }
}
void driver_list(){
    console_write_line("DRIVER                           CLASS           STATE");
    for(u32 i=0;i<MAX_DRIVERS;++i){
        const Driver& d=drivers[i];if(!d.registered)continue;
        console_write(d.name);u32 n=0;while(d.name[n])++n;while(n++<32u)console_put_char(' ');
        console_write(d.category);n=0;while(d.category[n])++n;while(n++<16u)console_put_char(' ');
        console_write_line(state_name(d.state));
    }
}
bool driver_self_test(){
    if(driver_register("KIX UNSAFE LEGACY","test",fake_start))
        return driver_test_fail("driver without a stop callback was accepted");
    if(find_driver("KIX TEST DRIVER")>=0||find_driver("KIX TEST FAIL")>=0||
       find_driver("KIX TEST NODEVICE")>=0||find_driver("KIX TEST RECOVER")>=0)
        return driver_test_fail("test driver name already registered");
    const u32 baseline=resource_active_count(),baseline_pages=memory_free_pages();
    probe_calls=start_calls=stop_calls=stop_failures=0;
    fake_start_success=true;fake_dma=fake_mmio=0;
    if(!driver_register_ex("KIX TEST DRIVER","test",fake_probe,fake_start,fake_stop))
        return driver_test_fail("registration failed");
    if(driver_register_ex("KIX TEST DRIVER","test",fake_probe,fake_start,fake_stop))
        return driver_test_fail("duplicate registration accepted");

    resource_test_inject_failure(RESOURCE_FAULT_CREATE,0u);
    if(driver_start("KIX TEST DRIVER"))return driver_test_fail("root Resource Object allocation fault was ignored");
    resource_test_clear_failures();
    if(resource_active_count()!=baseline||memory_free_pages()!=baseline_pages)
        return driver_test_fail("root Resource Object allocation leaked state");

    pmm_test_inject_failure(PMM_FAULT_ALLOC,0u);
    if(driver_start("KIX TEST DRIVER"))return driver_test_fail("DMA page allocation fault was ignored");
    pmm_test_clear_failures();
    if(resource_active_count()!=baseline||memory_free_pages()!=baseline_pages)
        return driver_test_fail("DMA allocation rollback leaked state");

    resource_test_inject_failure(RESOURCE_FAULT_CREATE,1u);
    if(driver_start("KIX TEST DRIVER"))return driver_test_fail("DMA Resource Object creation fault was ignored");
    resource_test_clear_failures();
    if(resource_active_count()!=baseline||memory_free_pages()!=baseline_pages)
        return driver_test_fail("DMA Resource Object creation rollback leaked state");

    resource_test_inject_failure(RESOURCE_FAULT_CREATE,2u);
    if(driver_start("KIX TEST DRIVER"))return driver_test_fail("MMIO Resource Object creation fault was ignored");
    resource_test_clear_failures();
    if(resource_active_count()!=baseline||memory_free_pages()!=baseline_pages)
        return driver_test_fail("MMIO Resource Object creation rollback leaked state");

    if(!driver_start("KIX TEST DRIVER"))return driver_test_fail("driver start after fault recovery failed");
    if(resource_active_count()!=baseline+3u||memory_free_pages()!=baseline_pages-2u||
       !fake_dma||!fake_mmio||probe_calls!=5u||start_calls!=4u)
        return driver_test_fail("active driver did not retain exactly root, DMA, and MMIO resources");
    if(!driver_start("KIX TEST DRIVER")||probe_calls!=5u||start_calls!=4u)
        return driver_test_fail("repeated start was not idempotent");
    {
        const i32 active_index=find_driver("KIX TEST DRIVER");
        if(active_index<0)return driver_test_fail("active test driver disappeared");
        Driver& test_driver=drivers[(u32)active_index];
        const bool was_started=test_driver.started;
        test_driver.started=false;
        const bool root_released=resource_release(test_driver.resource,DRIVER_RESOURCE_OWNER);
        test_driver.started=was_started;
        if(root_released||resource_active_count()!=baseline+3u||
           memory_free_pages()!=baseline_pages-2u)
            return driver_test_fail("driver root was released while child resources remained");
    }

    stop_failures=1u;
    if(driver_stop("KIX TEST DRIVER")||resource_active_count()!=baseline+3u||
       memory_free_pages()!=baseline_pages-2u)
        return driver_test_fail("failed hardware stop freed active device resources");

    resource_test_inject_failure(RESOURCE_FAULT_OWNER_RELEASE,0u);
    if(driver_stop("KIX TEST DRIVER")||resource_active_count()!=baseline+3u||
       memory_free_pages()!=baseline_pages-2u)
        return driver_test_fail("owner-release fault was not retryable");
    resource_test_clear_failures();

    pmm_test_inject_failure(PMM_FAULT_FREE,0u);
    if(driver_stop("KIX TEST DRIVER")||resource_active_count()!=baseline+2u||
       memory_free_pages()!=baseline_pages-2u)
        return driver_test_fail("DMA destructor failure did not preserve the remaining resource");
    pmm_test_clear_failures();

    if(!driver_stop("KIX TEST DRIVER")||resource_active_count()!=baseline||
       memory_free_pages()!=baseline_pages||stop_calls!=5u)
        return driver_test_fail("driver stop retry failed to reclaim all child and root resources");
    if(!driver_unregister("KIX TEST DRIVER"))
        return driver_test_fail("stopped driver could not be unregistered");

    fake_start_success=false;stop_failures=1u;
    if(!driver_register_ex("KIX TEST FAIL","test",fake_probe,fake_start,fake_stop))
        return driver_test_fail("failed-start test driver registration failed");
    if(driver_start("KIX TEST FAIL")||resource_active_count()!=baseline+3u||
       memory_free_pages()!=baseline_pages-2u)
        return driver_test_fail("partial-start resources were not retained after stop rollback failure");
    if(!driver_stop("KIX TEST FAIL")||resource_active_count()!=baseline||
       memory_free_pages()!=baseline_pages||!driver_unregister("KIX TEST FAIL"))
        return driver_test_fail("partial-start rollback retry did not reclaim resources");

    if(!driver_register_ex("KIX TEST NODEVICE","test",fake_probe_failure,fake_start,fake_stop))
        return driver_test_fail("no-device test driver registration failed");
    if(driver_start("KIX TEST NODEVICE")||resource_active_count()!=baseline||
       !driver_unregister("KIX TEST NODEVICE"))
        return driver_test_fail("probe failure allocated resources or could not be removed");

    fake_start_success=true;stop_failures=0;
    pmm_test_clear_failures();resource_test_clear_failures();
    if(!driver_register_ex("KIX TEST RECOVER","test",fake_probe,fake_start,fake_stop))
        return driver_test_fail("recovery test driver registration failed");
    if(!driver_start("KIX TEST RECOVER")||resource_active_count()!=baseline+3u||
       memory_free_pages()!=baseline_pages-2u)
        return driver_test_fail("recovery test driver did not start with owned resources");
    stop_failures=1u;
    if(driver_recover("KIX TEST RECOVER")||resource_active_count()!=baseline+3u||
       memory_free_pages()!=baseline_pages-2u)
        return driver_test_fail("recovery freed resources before a successful hardware stop");
    if(!driver_recover("KIX TEST RECOVER")||resource_active_count()!=baseline+3u||
       memory_free_pages()!=baseline_pages-2u)
        return driver_test_fail("recovery did not retry cleanup and restart the driver");
    if(!driver_stop("KIX TEST RECOVER")||resource_active_count()!=baseline||
       memory_free_pages()!=baseline_pages||!driver_unregister("KIX TEST RECOVER"))
        return driver_test_fail("recovered driver could not be stopped and unregistered");
    return resource_active_count()==baseline&&memory_free_pages()==baseline_pages?
        true:driver_test_fail("final resource/page accounting did not return to baseline");
}
