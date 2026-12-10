#include "kix_program.h"
#include "kix_ui.h"
#include "png_decoder.hpp"

#define WALL_W 320u
#define WALL_H 240u

namespace {
unsigned char* frame=0;
const char* themes[12]={
 "OCEAN","MIDNIGHT","BLUE GRID","VIOLET","CYAN","FOREST",
 "EMBER","SKY","NEBULA TONE","DARK BLUE","GRAPHITE","AURORA"
};
const char* pictures[4]={"NEBULA.PNG","DAWN.PNG","FOREST.PNG","CIRCUIT.PNG"};
unsigned int selected=0;

void draw(){
 kixui_rect(frame,WALL_W,WALL_H,0,0,WALL_W,WALL_H,6,15,26);
 kixui_rect(frame,WALL_W,WALL_H,0,0,WALL_W,20,15,55,78);
 kixui_text(frame,WALL_W,WALL_H,8,7,"WALLPAPER SETTINGS / RING 3",155,226,255);
 kixui_text(frame,WALL_W,WALL_H,8,28,"UP/DOWN SELECT   ENTER APPLY   ESC EXIT",143,210,233);
 for(unsigned int i=0;i<12u;++i){
  int y=48+(int)i*12;
  if(selected==i)kixui_rect(frame,WALL_W,WALL_H,5,y-2,148,11,24,58,84);
  kixui_text(frame,WALL_W,WALL_H,12,y,themes[i],220,238,247);
 }
 kixui_text(frame,WALL_W,WALL_H,174,48,"PNG WALLPAPERS",140,216,238);
 for(unsigned int i=0;i<4u;++i){
  int y=66+(int)i*20;
  if(selected==12u+i)kixui_rect(frame,WALL_W,WALL_H,169,y-3,143,15,24,58,84);
  kixui_text(frame,WALL_W,WALL_H,176,y,pictures[i],220,238,247);
 }
 kixui_text(frame,WALL_W,WALL_H,8,224,"CHANGES APPLY IMMEDIATELY",127,203,225);
}

int apply(const KixProgramAPI* api){
 if(selected<12u)return api->wallpaper_set_theme(selected)==0;
 unsigned int index=selected-12u;
 if(index>=4u||!api->file_read)return 0;
 unsigned int bytes=0;
 if(api->file_read(pictures[index],pngring3::file_data,
       pngring3::PNG_FILE_CAPACITY,&bytes)!=0||
    bytes<8u||bytes>=pngring3::PNG_FILE_CAPACITY||
    !pngring3::decode_png(pngring3::file_data,bytes)){
  api->puts("KIXWALLPAPER_PNG_DECODE_FAIL\n");
  return 0;
 }
 if(pngring3::image_width>512u||pngring3::image_height>512u||
    !pngring3::image_width||!pngring3::image_height||
    pngring3::image_rgb_size!=pngring3::image_width*pngring3::image_height*3u){
  api->puts("KIXWALLPAPER_PNG_DIMENSIONS_FAIL\n");
  return 0;
 }
 api->puts("KIXWALLPAPER_PNG_DECODE_PASS\n");
 return api->wallpaper_set_rgb24(pngring3::rgb_data,
     pngring3::image_width,pngring3::image_height)==0;
}
} // namespace

extern "C" void _start(const KixProgramAPI* api){
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||
    !api->gui_poll_key||!api->sleep||!api->file_read||
    !api->wallpaper_set_theme||!api->wallpaper_set_rgb24)return;
 frame=(unsigned char*)api->alloc(WALL_W*WALL_H*3u);
 if(!frame)return;
 unsigned int win=api->gui_open("Wallpaper Settings - Ring 3");
 if(!win){api->free(frame);frame=0;return;}
 api->puts("KIXWALLPAPER_RING3_READY\n");
 int done=0;
 draw();
 (void)api->gui_blit(win,frame,WALL_W,WALL_H);
 while(!done){
  int key=api->gui_poll_key(win);
  if(key==27)done=1;
  else if(key==KIX_KEY_UP&&selected)--selected;
  else if(key==KIX_KEY_DOWN&&selected<15u)++selected;
  else if(key=='\n'){
   if(apply(api))api->puts("KIXWALLPAPER_RING3_APPLY_PASS\n");
   else api->puts("KIXWALLPAPER_RING3_APPLY_FAIL\n");
  }
  if(key>=0){
   draw();
   (void)api->gui_blit(win,frame,WALL_W,WALL_H);
  }
  api->sleep(2u);
 }
 (void)api->gui_close(win);
 api->free(frame);
 frame=0;
 api->puts("KIXWALLPAPER_RING3_DONE\n");
}
