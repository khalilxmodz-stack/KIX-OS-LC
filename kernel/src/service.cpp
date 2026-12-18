#include "service.hpp"
#include "console.hpp"
namespace {
const u32 MAX_SERVICES=12u;
struct Service{char name[20];ServiceStartFunction start;ServiceStopFunction stop;bool running;bool essential;};
Service services[MAX_SERVICES];u32 service_count=0,uptime_ticks=0;
bool uptime_start(){uptime_ticks=0;return true;}void uptime_stop(){}
bool name_equals(const char* a,const char* b){if(!a||!b)return false;while(*a&&*b){if(*a++!=*b++)return false;}return *a==0&&*b==0;}
Service* find_service(const char* name){for(u32 i=0;i<service_count;++i)if(name_equals(services[i].name,name))return &services[i];return 0;}
}
void service_manager_init(){for(u32 i=0;i<MAX_SERVICES;++i)services[i]={};service_count=0;uptime_ticks=0;service_register("uptime",uptime_start,uptime_stop,false,true);}
bool service_register(const char* name,ServiceStartFunction start,ServiceStopFunction stop,bool essential,bool autostart){
 if(!name||!*name||service_count>=MAX_SERVICES||find_service(name))return false;
 Service& s=services[service_count];u32 n=0;while(name[n]&&n<sizeof(s.name)-1u){s.name[n]=name[n];++n;}s.name[n]=0;
 s.start=start;s.stop=stop;s.running=false;s.essential=essential;++service_count;
 if(autostart)return service_start(s.name);return true;
}
bool service_start(const char* name){Service* s=find_service(name);if(!s)return false;if(s->running)return true;if(s->start&&!s->start())return false;s->running=true;return true;}
bool service_stop(const char* name){Service* s=find_service(name);if(!s||s->essential)return false;if(!s->running)return true;if(s->stop)s->stop();s->running=false;return true;}
void service_list(){
 console_write_line("SERVICE             STATE");
 for(u32 i=0;i<service_count;++i){console_write(services[i].name);u32 n=0;while(services[i].name[n])++n;while(n++<20u)console_put_char(' ');console_write_line(services[i].running?"RUNNING":"STOPPED");}
}
void service_timer_tick(){Service* s=find_service("uptime");if(s&&s->running)++uptime_ticks;}
u32 service_uptime_seconds(){return uptime_ticks/100u;}

u32 service_uptime_ticks(){return uptime_ticks;}
