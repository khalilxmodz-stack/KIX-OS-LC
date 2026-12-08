#include "kix_program.h"
#include "kix_ui.h"
#define W 320u
#define H 240u
#define IMAGE_MAX (512u*512u*3u)
static unsigned char* frame;
static unsigned char* image;
static const char* themes[12]={"OCEAN","MIDNIGHT","BLUE GRID","VIOLET","CYAN","FOREST","EMBER","SKY","NEBULA TONE","DARK BLUE","GRAPHITE","AURORA"};
static const char* pictures[4]={"NEBULA.PNG","DAWN.PNG","FOREST.PNG","CIRCUIT.PNG"};
static unsigned int selected=0;
static void draw(void){
 kixui_rect(frame,W,H,0,0,W,H,6,15,26);kixui_rect(frame,W,H,0,0,W,20,15,55,78);
 kixui_text(frame,W,H,8,7,"WALLPAPER SETTINGS / RING 3",155,226,255);
 kixui_text(frame,W,H,8,28,"UP/DOWN SELECT   ENTER APPLY   ESC EXIT",143,210,233);
 for(unsigned int i=0;i<12u;++i){int y=48+(int)i*12;if(selected==i)kixui_rect(frame,W,H,5,y-2,148,11,24,58,84);kixui_text(frame,W,H,12,y,themes[i],220,238,247);}
 kixui_text(frame,W,H,174,48,"PNG WALLPAPERS",140,216,238);
 for(unsigned int i=0;i<4u;++i){int y=66+(int)i*20;if(selected==12u+i)kixui_rect(frame,W,H,169,y-3,143,15,24,58,84);kixui_text(frame,W,H,176,y,pictures[i],220,238,247);}
 kixui_text(frame,W,H,8,224,"CHANGES APPLY IMMEDIATELY",127,203,225);
}
static int apply(const KixProgramAPI* api){
 if(selected<12u)return api->wallpaper_set_theme(selected)==0;
 unsigned int index=selected-12u,dimensions[2]={0,0};
 if(index>=4u||api->png_decode(pictures[index],image,IMAGE_MAX,dimensions)!=0)return 0;
 return api->wallpaper_set_rgb24(image,dimensions[0],dimensions[1])==0;
}
void _start(const KixProgramAPI* api){
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||!api->gui_poll_key||!api->sleep||!api->png_decode||!api->wallpaper_set_theme||!api->wallpaper_set_rgb24)return;
 frame=(unsigned char*)api->alloc(W*H*3u);image=(unsigned char*)api->alloc(IMAGE_MAX);
 if(!frame||!image){if(frame)api->free(frame);if(image)api->free(image);return;}
 unsigned int win=api->gui_open("Wallpaper Settings - Ring 3");
 if(!win){api->free(image);api->free(frame);return;}
 api->puts("KIXWALLPAPER_RING3_READY\n");
 int done=0;draw();(void)api->gui_blit(win,frame,W,H);
 while(!done){
  int key=api->gui_poll_key(win);
  if(key==27)done=1;
  else if(key==KIX_KEY_UP&&selected)--selected;
  else if(key==KIX_KEY_DOWN&&selected<15u)++selected;
  else if(key=='\n'){
   if(apply(api))api->puts("KIXWALLPAPER_RING3_APPLY_PASS\n");
   else api->puts("KIXWALLPAPER_RING3_APPLY_FAIL\n");
  }
  if(key>=0){draw();(void)api->gui_blit(win,frame,W,H);}
  api->sleep(2u);
 }
 (void)api->gui_close(win);api->free(image);api->free(frame);api->puts("KIXWALLPAPER_RING3_DONE\n");
}