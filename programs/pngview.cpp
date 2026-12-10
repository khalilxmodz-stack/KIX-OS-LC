#include "kix_program.h"
#include "kix_ui.h"
#include "png_decoder.hpp"

#define VIEW_W 320u
#define VIEW_H 240u
namespace {
unsigned char* frame=0;
char selected_name[13];
KixFileEntry entries[32];
unsigned int entry_count=0,selected=0;
unsigned int image_w=0,image_h=0,zoom=100u,list_offset=0u;
static void copy_name(char* out,const char* in){
 unsigned int i=0;while(in&&in[i]&&i<12u){out[i]=in[i];++i;}out[i]=0;
}
static int is_png(const char* name){
 unsigned int n=0;while(name&&name[n])++n;if(n<5u||name[n-4u]!='.')return 0;
 char a=name[n-3u],b=name[n-2u],c=name[n-1u];
 if(a>='a'&&a<='z')a=(char)(a-'a'+'A');
 if(b>='a'&&b<='z')b=(char)(b-'a'+'A');
 if(c>='a'&&c<='z')c=(char)(c-'a'+'A');
 return a=='P'&&b=='N'&&c=='G';
}
static void refresh(const KixProgramAPI* api){
 KixFileEntry all[32];unsigned int count=0;entry_count=0;selected=0;
 if(api->file_list(all,32u,&count)!=0)return;
 if(count>32u)count=32u;
 for(unsigned int i=0;i<count&&entry_count<32u;++i)
  if(!all[i].is_directory&&is_png(all[i].name))entries[entry_count++]=all[i];
}
static int decode(const KixProgramAPI* api,const char* name){
 unsigned int bytes=0;
 pngring3::status[0]=0;
 if(!name||!api->file_read||
    api->file_read(name,pngring3::file_data,pngring3::PNG_FILE_CAPACITY,&bytes)!=0||
    bytes<8u||bytes>=pngring3::PNG_FILE_CAPACITY||
    !pngring3::decode_png(pngring3::file_data,bytes)){
  image_w=image_h=0;
  return 0;
 }
 image_w=pngring3::image_width;image_h=pngring3::image_height;zoom=100u;
 if(!image_w||!image_h||image_w>512u||image_h>512u||
    pngring3::image_rgb_size!=image_w*image_h*3u){image_w=image_h=0;return 0;}
 copy_name(selected_name,name);
 api->puts("KIXPNG_RING3_DECODE_PASS\n");
 api->puts("KIXPNG_RING3_LOAD_PASS\n");
 return 1;
}
static void draw(const char* message){
 kixui_rect(frame,VIEW_W,VIEW_H,0,0,VIEW_W,VIEW_H,6,15,26);
 kixui_rect(frame,VIEW_W,VIEW_H,0,0,VIEW_W,20,15,55,78);
 kixui_text(frame,VIEW_W,VIEW_H,8,7,"KIX PNG VIEWER / ISOLATED RING 3",155,226,255);
 if(image_w&&image_h){
  unsigned int maxw=300u,maxh=174u,fitw=maxw,fith=(image_h*fitw)/image_w;
  if(fith>maxh){fith=maxh;fitw=(image_w*fith)/image_h;}
  unsigned int ow=fitw*zoom/100u,oh=fith*zoom/100u;if(!ow)ow=1u;if(!oh)oh=1u;
  unsigned int draww=ow>maxw?maxw:ow,drawh=oh>maxh?maxh:oh;
  unsigned int cropx=ow>draww?(ow-draww)/2u:0u,cropy=oh>drawh?(oh-drawh)/2u:0u;
  unsigned int ox=(VIEW_W-draww)/2u,oy=37u+(maxh-drawh)/2u;
  kixui_rect(frame,VIEW_W,VIEW_H,(int)ox-2,(int)oy-2,(int)draww+4,(int)drawh+4,105,142,165);
  for(unsigned int y=0;y<drawh;++y)for(unsigned int x=0;x<draww;++x){
   unsigned int sx=(cropx+x)*image_w/ow,sy=(cropy+y)*image_h/oh;
   unsigned int si=(sy*image_w+sx)*3u,di=((oy+y)*VIEW_W+ox+x)*3u;
   frame[di]=pngring3::rgb_data[si];frame[di+1u]=pngring3::rgb_data[si+1u];frame[di+2u]=pngring3::rgb_data[si+2u];
  }
  kixui_text(frame,VIEW_W,VIEW_H,8,218,selected_name,202,228,241);
  kixui_text(frame,VIEW_W,VIEW_H,135,218,"W WALLPAPER  B LIST  +/- ZOOM  ESC",126,211,236);
 }else{
  kixui_text(frame,VIEW_W,VIEW_H,8,32,"SELECT A PNG FILE / ENTER OPEN",143,210,233);
  for(unsigned int i=list_offset;i<entry_count&&i<list_offset+8u;++i){
   unsigned int row=i-list_offset;int y=53+(int)row*18;
   if(i==selected)kixui_rect(frame,VIEW_W,VIEW_H,5,y-3,310,15,24,58,84);
   kixui_text(frame,VIEW_W,VIEW_H,12,y,entries[i].name,222,238,247);
  }
  if(!entry_count)kixui_text(frame,VIEW_W,VIEW_H,8,75,"NO PNG FILES FOUND",255,185,144);
 }
 const char* text=message&&*message?message:pngring3::status;
 if(text&&*text)kixui_text(frame,VIEW_W,VIEW_H,8,232,text,255,208,130);
}
static int read_requested(const KixProgramAPI* api){
 unsigned char name[20]={0};unsigned int bytes=0;
 if(api->file_read("PNGNAME.TXT",name,sizeof(name)-1u,&bytes)==0&&bytes&&bytes<13u){
  while(bytes&&(name[bytes-1u]=='\n'||name[bytes-1u]=='\r'||name[bytes-1u]==0))--bytes;
  if(!bytes)return 0;
  name[bytes]=0;
  return decode(api,(const char*)name);
 }
 refresh(api);
 if(entry_count){copy_name(selected_name,entries[0].name);return decode(api,selected_name);}
 return 0;
}
}
extern "C" void _start(const KixProgramAPI* api){
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||
    !api->gui_poll_key||!api->sleep||!api->file_read||!api->file_list)return;
 frame=(unsigned char*)api->alloc(VIEW_W*VIEW_H*3u);
 if(!frame){api->puts("KIXPNG: framebuffer allocation failed.\n");return;}
 unsigned int win=api->gui_open("PNG Image Viewer - Ring 3");
 if(!win){api->free(frame);frame=0;return;}
 api->puts("KIXPNG_RING3_READY\n");
 char message[48]="";
 if(!read_requested(api))copy_name(message,"PNG OPEN FAILED");
 draw(message);(void)api->gui_blit(win,frame,VIEW_W,VIEW_H);
 int done=0;
 while(!done){
  int key=api->gui_poll_key(win);
  if(key==27)done=1;
  else if((key==KIX_KEY_UP||key==KIX_KEY_DOWN)&&!image_w){
   if(key==KIX_KEY_UP&&selected)--selected;
   if(key==KIX_KEY_DOWN&&selected+1u<entry_count)++selected;
   if(selected<list_offset)list_offset=selected;
   if(selected>=list_offset+8u)list_offset=selected-7u;
  }else if((key=='\n'||key=='\r')&&!image_w){
   if(selected<entry_count&&decode(api,entries[selected].name))message[0]=0;
   else copy_name(message,"PNG OPEN FAILED");
  }else if(key=='b'||key=='B'){
   image_w=image_h=0;refresh(api);message[0]=0;
  }else if(key=='w'||key=='W'){
   if(image_w&&api->wallpaper_set_rgb24&&
      api->wallpaper_set_rgb24(pngring3::rgb_data,image_w,image_h)==0)
    copy_name(message,"WALLPAPER APPLIED");
   else copy_name(message,"WALLPAPER FAILED");
  }else if(key=='+'||key=='='){zoom=zoom<400u?zoom+25u:400u;copy_name(message,"ZOOM SET");}
  else if(key=='-'){zoom=zoom>25u?zoom-25u:25u;copy_name(message,"ZOOM SET");}
  else if(key=='r'||key=='R'){if(image_w){if(!decode(api,selected_name))copy_name(message,"PNG RELOAD FAILED");}else refresh(api);}
  if(key>=0){draw(message);(void)api->gui_blit(win,frame,VIEW_W,VIEW_H);}
  api->sleep(2u);
 }
 (void)api->gui_close(win);api->free(frame);frame=0;
 api->puts("KIXPNG_RING3_DONE\n");
}
