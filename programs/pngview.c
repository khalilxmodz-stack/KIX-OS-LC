#include "kix_program.h"
#include "kix_ui.h"
#define W 320u
#define H 240u
#define IMAGE_MAX (512u*512u*3u)
static unsigned char* frame;
static unsigned char* image;
static unsigned int image_w=0,image_h=0;
static char selected_name[13];
static KixFileEntry entries[32];
static unsigned int entry_count=0,selected=0;
static void copy_name(char* out,const char* in){unsigned int i=0;while(in&&in[i]&&i<12u){out[i]=in[i];++i;}out[i]=0;}
static int is_png(const char* name){
 unsigned int n=0;while(name&&name[n])++n;if(n<5u||name[n-4u]!='.')return 0;
 char a=name[n-3u],b=name[n-2u],c=name[n-1u];
 if(a>='a'&&a<='z')a=(char)(a-'a'+'A');
 if(b>='a'&&b<='z')b=(char)(b-'a'+'A');
 if(c>='a'&&c<='z')c=(char)(c-'a'+'A');
 return a=='P'&&b=='N'&&c=='G';
}
static void refresh(const KixProgramAPI* api){
 unsigned int count=0;entry_count=0;selected=0;
 if(api->file_list(entries,32u,&count)!=0)return;
 for(unsigned int i=0;i<count&&entry_count<32u;++i)if(!entries[i].is_directory&&is_png(entries[i].name))++entry_count;
}
static int file_at(unsigned int index,const KixProgramAPI* api){
 unsigned int count=0;if(api->file_list(entries,32u,&count)!=0)return 0;
 unsigned int found=0;
 for(unsigned int i=0;i<count;++i)if(!entries[i].is_directory&&is_png(entries[i].name)){
  if(found++==index){copy_name(selected_name,entries[i].name);return 1;}
 }
 return 0;
}
static int decode(const KixProgramAPI* api,const char* name){
 unsigned int dimensions[2]={0,0};
 if(!name||!api->png_decode||api->png_decode(name,image,IMAGE_MAX,dimensions)!=0)return 0;
 image_w=dimensions[0];image_h=dimensions[1];
 if(!image_w||!image_h||image_w>512u||image_h>512u)return 0;
 copy_name(selected_name,name);
 api->puts("KIXPNG_RING3_LOAD_PASS\n");
 return 1;
}
static int read_requested(const KixProgramAPI* api){
 unsigned char name[20]={0};unsigned int bytes=0;
 if(api->file_read("PNGNAME.TXT",name,sizeof(name)-1u,&bytes)==0&&bytes&&bytes<13u){
  name[bytes]=0;return decode(api,(const char*)name);
 }
 refresh(api);
 if(entry_count&&file_at(0u,api))return decode(api,selected_name);
 return 0;
}
static void draw(const char* status){
 kixui_rect(frame,W,H,0,0,W,H,6,15,26);kixui_rect(frame,W,H,0,0,W,20,15,55,78);
 kixui_text(frame,W,H,8,7,"KIX PNG VIEWER / RING 3",155,226,255);
 if(image_w&&image_h){
  unsigned int maxw=300u,maxh=174u,ow=maxw,oh=(image_h*ow)/image_w;
  if(oh>maxh){oh=maxh;ow=(image_w*oh)/image_h;}
  unsigned int ox=(W-ow)/2u,oy=37u+(maxh-oh)/2u;
  kixui_rect(frame,W,H,(int)ox-2,(int)oy-2,(int)ow+4,(int)oh+4,105,142,165);
  for(unsigned int y=0;y<oh;++y)for(unsigned int x=0;x<ow;++x){
   unsigned int sx=x*image_w/ow,sy=y*image_h/oh,si=(sy*image_w+sx)*3u,di=((oy+y)*W+ox+x)*3u;
   frame[di]=image[si];frame[di+1u]=image[si+1u];frame[di+2u]=image[si+2u];
  }
  kixui_text(frame,W,H,8,218,selected_name,202,228,241);
  kixui_text(frame,W,H,135,218,"W WALLPAPER  B LIST  ESC EXIT",126,211,236);
 }else{
  kixui_text(frame,W,H,8,32,"SELECT A PNG FILE / ENTER OPEN",143,210,233);
  for(unsigned int i=0;i<8u&&i<entry_count;++i){
   int y=53+(int)i*18;if(i==selected)kixui_rect(frame,W,H,5,y-3,310,15,24,58,84);
   kixui_text(frame,W,H,12,y,entries[i].name,222,238,247);
  }
  if(!entry_count)kixui_text(frame,W,H,8,75,"NO PNG FILES FOUND",255,185,144);
 }
 if(status&&*status)kixui_text(frame,W,H,8,232,status,255,208,130);
}
void _start(const KixProgramAPI* api){
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||!api->gui_poll_key||!api->sleep||!api->file_read||!api->file_list||!api->png_decode)return;
 frame=(unsigned char*)api->alloc(W*H*3u);image=(unsigned char*)api->alloc(IMAGE_MAX);
 if(!frame||!image){if(frame)api->free(frame);if(image)api->free(image);return;}
 unsigned int win=api->gui_open("PNG Image Viewer - Ring 3");
 if(!win){api->free(image);api->free(frame);return;}
 api->puts("KIXPNG_RING3_READY\n");
 char status[48]="";
 if(!read_requested(api))copy_name(status,"PNG DECODE FAILED");
 int done=0;draw(status);(void)api->gui_blit(win,frame,W,H);
 while(!done){
  int key=api->gui_poll_key(win);
  if(key==27)done=1;
  else if(key=='b'||key=='B'){image_w=image_h=0;refresh(api);status[0]=0;}
  else if((key==KIX_KEY_UP||key==KIX_KEY_DOWN)&&!image_w){
   if(key==KIX_KEY_UP&&selected)--selected;
   if(key==KIX_KEY_DOWN&&selected+1u<entry_count)++selected;
  }else if(key=='\n'&&!image_w){
   if(file_at(selected,api)&&decode(api,selected_name))status[0]=0;else copy_name(status,"PNG OPEN FAILED");
  }else if(key=='w'||key=='W'){
   if(image_w&&api->wallpaper_set_rgb24(image,image_w,image_h)==0){api->puts("KIXPNG_RING3_WALLPAPER_PASS\n");copy_name(status,"WALLPAPER APPLIED");}
   else copy_name(status,"WALLPAPER FAILED");
  }else if(key=='r'||key=='R'){
   if(image_w&&decode(api,selected_name))status[0]=0;else if(!image_w){refresh(api);status[0]=0;}
  }
  if(key>=0){draw(status);(void)api->gui_blit(win,frame,W,H);}
  api->sleep(2u);
 }
 (void)api->gui_close(win);api->free(image);api->free(frame);api->puts("KIXPNG_RING3_DONE\n");
}