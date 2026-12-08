#include "kix_program.h"
#include "kix_ui.h"
#define W 320u
#define H 240u
static unsigned char* frame;
static KixSystemInfo snapshot;
static void draw_bar(unsigned int x,unsigned int y,unsigned int width,unsigned int height,
                     unsigned int value,unsigned int maximum){
 unsigned int fill=maximum?(value*width)/maximum:0u;
 if(fill>width)fill=width;
 kixui_rect(frame,W,H,(int)x,(int)y,(int)width,(int)height,17,31,47);
 if(fill)kixui_rect(frame,W,H,(int)x,(int)y,(int)fill,(int)height,40,166,206);
}
static void draw(void){
 unsigned int total_mb=snapshot.total_pages/256u,used_mb=snapshot.used_pages/256u;
 unsigned int free_mb=snapshot.free_pages/256u;
 kixui_rect(frame,W,H,0,0,W,H,7,11,22,34);
 kixui_rect(frame,W,H,0,0,W,22,14,53,78);
 kixui_text(frame,W,H,8,7,"KIX SYSTEM MONITOR - RING 3",158,226,255);
 kixui_text(frame,W,H,10,37,"PHYSICAL MEMORY",135,198,224);
 kixui_text(frame,W,H,10,58,"TOTAL MB",145,188,210);kixui_number(frame,W,H,104,58,total_mb,226,239,247);
 kixui_text(frame,W,H,10,76,"USED MB",145,188,210);kixui_number(frame,W,H,104,76,used_mb,235,197,140);
 kixui_text(frame,W,H,10,94,"FREE MB",145,188,210);kixui_number(frame,W,H,104,94,free_mb,120,226,177);
 draw_bar(10,115,296,8,snapshot.used_pages,snapshot.total_pages);
 kixui_text(frame,W,H,10,137,"KERNEL HEAP",135,198,224);
 kixui_text(frame,W,H,10,157,"RESERVED",145,188,210);kixui_number(frame,W,H,104,157,snapshot.heap_reserved_bytes,226,239,247);
 kixui_text(frame,W,H,10,175,"IN USE",145,188,210);kixui_number(frame,W,H,104,175,snapshot.heap_used_bytes,226,239,247);
 kixui_text(frame,W,H,10,193,"PROCESSES",145,188,210);kixui_number(frame,W,H,104,193,snapshot.process_count,226,239,247);
 kixui_text(frame,W,H,184,193,"UPTIME SEC",145,188,210);kixui_number(frame,W,H,260,193,snapshot.uptime_ticks/100u,226,239,247);
 kixui_rect(frame,W,H,0,218,W,22,9,20,32);
 kixui_text(frame,W,H,8,224,"R REFRESH    ESC CLOSE",138,210,235);
}
void _start(const KixProgramAPI* api){
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||
    !api->gui_poll_key||!api->sleep||!api->system_info)return;
 frame=(unsigned char*)api->alloc(W*H*3u);if(!frame)return;
 unsigned int win=api->gui_open("KIX System Monitor - Ring 3");
 if(!win){api->free(frame);return;}
 if(api->system_info(&snapshot)!=0)api->puts("KIXSYSMON_INFO_ERROR\n");
 api->puts("KIXSYSMON_RING3_READY\n");int done=0;draw();(void)api->gui_blit(win,frame,W,H);
 while(!done){
  int key=api->gui_poll_key(win);
  if(key==27)done=1;
  else if(key=='r'||key=='R'){if(api->system_info(&snapshot)!=0)api->puts("KIXSYSMON_INFO_ERROR\n");}
  if(key>=0){draw();(void)api->gui_blit(win,frame,W,H);}
  api->sleep(5u);
 }
 (void)api->gui_close(win);api->free(frame);api->puts("KIXSYSMON_DONE\n");
}
