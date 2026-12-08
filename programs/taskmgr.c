#include "kix_program.h"
#include "kix_ui.h"
#define W 320u
#define H 240u
static unsigned char* frame;
static KixSystemInfo snapshot;
static const char* state_name(unsigned int state){
 switch(state){case 1:return "READY";case 2:return "RUN";case 3:return "WAIT";case 4:return "EXIT";default:return "FREE";}
}
static int refresh(const KixProgramAPI* api){
 if(!api->system_info||api->system_info(&snapshot)!=0)return 0;
 return 1;
}
static void draw(void){
 kixui_rect(frame,W,H,0,0,W,H,7,11,22,34);
 kixui_rect(frame,W,H,0,0,W,22,14,53,78);
 kixui_text(frame,W,H,8,7,"KIX TASK MANAGER - RING 3",158,226,255);
 kixui_text(frame,W,H,7,29,"PID   STATE   MEMORY PAGES   PROCESS",139,198,222);
 for(unsigned int i=0;i<6u&&i<snapshot.process_count;++i){
  const KixProcessInfo* p=&snapshot.processes[i];int y=49+(int)i*22;
  if(i&1u)kixui_rect(frame,W,H,4,y-3,312,20,12,25,39);
  kixui_number(frame,W,H,8,y,p->pid,205,228,240);
  kixui_text(frame,W,H,52,y,state_name(p->state),120,218,185);
  kixui_number(frame,W,H,113,y,p->memory_pages,170,205,225);
  kixui_text(frame,W,H,211,y,p->name,220,235,244);
 }
 if(!snapshot.process_count)kixui_text(frame,W,H,8,76,"NO ACTIVE PROCESSES",220,190,140);
 kixui_rect(frame,W,H,0,210,W,30,9,20,32);
 kixui_text(frame,W,H,8,218,"R REFRESH    ESC CLOSE",138,210,235);
 kixui_text(frame,W,H,8,230,"READ-ONLY PROCESS SNAPSHOT",107,174,198);
}
void _start(const KixProgramAPI* api){
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||
    !api->gui_poll_key||!api->sleep||!api->system_info)return;
 frame=(unsigned char*)api->alloc(W*H*3u);if(!frame)return;
 unsigned int win=api->gui_open("KIX Task Manager - Ring 3");
 if(!win){api->free(frame);return;}
 if(!refresh(api))api->puts("KIXTASKMGR_INFO_ERROR\n");
 api->puts("KIXTASKMGR_RING3_READY\n");int done=0;draw();(void)api->gui_blit(win,frame,W,H);
 while(!done){
  int key=api->gui_poll_key(win);
  if(key==27)done=1;
  else if(key=='r'||key=='R'){if(!refresh(api))api->puts("KIXTASKMGR_INFO_ERROR\n");}
  if(key>=0){draw();(void)api->gui_blit(win,frame,W,H);}
  api->sleep(2u);
 }
 (void)api->gui_close(win);api->free(frame);api->puts("KIXTASKMGR_DONE\n");
}
