#include "kix_program.h"
#include "kix_ui.h"
#define W 320u
#define H 240u
#define FILE_CAP 524288u
#define PCM_CHUNK_FRAMES 4096u
#define PCM_CHUNK_BYTES (PCM_CHUNK_FRAMES*4u)
#define MAX_FILES 32u
static unsigned char* frame;
static unsigned char* file_data;
static unsigned char* pcm_data;
static KixFileEntry entries[MAX_FILES];
static unsigned int file_count=0,selected=0;
static const char* status_text="SELECT A WAV FILE";
static unsigned int read_u16(const unsigned char* p){return (unsigned int)p[0]|((unsigned int)p[1]<<8);}
static unsigned int read_u32(const unsigned char* p){return (unsigned int)p[0]|((unsigned int)p[1]<<8)|((unsigned int)p[2]<<16)|((unsigned int)p[3]<<24);}
static int same4(const unsigned char* p,const char* s){return p[0]==(unsigned char)s[0]&&p[1]==(unsigned char)s[1]&&p[2]==(unsigned char)s[2]&&p[3]==(unsigned char)s[3];}
static int is_wav(const char* name){
 unsigned int n=0;while(name[n])++n;if(n<5u||name[n-4u]!='.')return 0;
 char a=name[n-3u],b=name[n-2u],c=name[n-1u];
 if(a>='a'&&a<='z')a=(char)(a-'a'+'A');
 if(b>='a'&&b<='z')b=(char)(b-'a'+'A');
 if(c>='a'&&c<='z')c=(char)(c-'a'+'A');
 return a=='W'&&b=='A'&&c=='V';
}
static void refresh(const KixProgramAPI* api){
 KixFileEntry list[MAX_FILES];unsigned int count=0;file_count=0;selected=0;
 if(!api->file_list||api->file_list(list,MAX_FILES,&count)!=0)return;
 for(unsigned int i=0;i<count&&file_count<MAX_FILES;++i)
  if(!list[i].is_directory&&is_wav(list[i].name))entries[file_count++]=list[i];
}
static void draw(const char* status){
 kixui_rect(frame,W,H,0,0,W,H,7,13,24);kixui_rect(frame,W,H,0,0,W,22,13,49,74);
 kixui_text(frame,W,H,8,7,"KIX WAV PLAYER - AC97 PCM",157,226,255);
 kixui_text(frame,W,H,8,29,"UP/DOWN SELECT   ENTER PLAY   R REFRESH",142,204,226);
 for(unsigned int i=0;i<10u&&i<file_count;++i){
  int y=51+(int)i*15;
  if(i==selected)kixui_rect(frame,W,H,5,y-2,310,14,24,60,83);
  kixui_text(frame,W,H,13,y,entries[i].name,226,239,247);
  kixui_number(frame,W,H,244,y,entries[i].size,139,189,214);
 }
 if(!file_count)kixui_text(frame,W,H,12,82,"NO WAV FILES ON THE ROOT USB VOLUME",232,190,139);
 kixui_text(frame,W,H,8,204,status,120,224,168);
 kixui_text(frame,W,H,8,224,"PCM WAV 8/16-BIT MONO/STEREO  |  ESC CLOSE",126,190,215);
}
static int parse_wav(unsigned int length,unsigned int* data_offset,unsigned int* data_size,
 unsigned int* sample_rate,unsigned int* channels,unsigned int* bits,unsigned int* block_align){
 unsigned int at=12u;int fmt_found=0,data_found=0;unsigned int format=0;
 if(length<12u||!same4(file_data,"RIFF")||!same4(file_data+8u,"WAVE"))return 0;
 while(at<=length&&length-at>=8u){
  const unsigned char* chunk=file_data+at;unsigned int size=read_u32(chunk+4u),payload=at+8u;
  if(size>length-payload)return 0;
  if(same4(chunk,"fmt ")){
   if(size<16u)return 0;
   format=read_u16(file_data+payload);
   *channels=read_u16(file_data+payload+2u);*sample_rate=read_u32(file_data+payload+4u);
   *block_align=read_u16(file_data+payload+12u);*bits=read_u16(file_data+payload+14u);fmt_found=1;
  }else if(same4(chunk,"data")){*data_offset=payload;*data_size=size;data_found=1;}
  if(size>0xFFFFFFFFu-payload-1u)return 0;
  at=payload+size+(size&1u);
  if(fmt_found&&data_found)break;
 }
 if(!fmt_found||!data_found||format!=1u||(*channels!=1u&&*channels!=2u)||
    (*bits!=8u&&*bits!=16u)||*sample_rate<8000u||*sample_rate>48000u)return 0;
 if(*block_align!=(*channels)*(*bits/8u)||!*block_align||!*data_size||(*data_size%*block_align))return 0;
 return 1;
}
static short sample_at(const unsigned char* p,unsigned int bits){
 if(bits==8u)return (short)(((int)p[0]-128)*256);
 return (short)(unsigned short)((unsigned int)p[0]|((unsigned int)p[1]<<8));
}
static int play_file(const KixProgramAPI* api,const char* filename){
 unsigned int length=0,data_at=0,data_size=0,rate=0,channels=0,bits=0,align=0;
 if(api->file_read(filename,file_data,FILE_CAP,&length)!=0||!parse_wav(length,&data_at,&data_size,&rate,&channels,&bits,&align))return 0;
 const unsigned int frames=data_size/align;
 const unsigned int output_frames=(frames/rate)*48000u+((frames%rate)*48000u)/rate;
 const unsigned int step=(rate*65536u)/48000u;
 unsigned int done=0,source_index=0,fraction=0;
 api->puts("KIXWAV_PLAY_START\n");
 while(done<output_frames){
  unsigned int count=output_frames-done;if(count>PCM_CHUNK_FRAMES)count=PCM_CHUNK_FRAMES;
  for(unsigned int i=0;i<count;++i){
   unsigned int index=source_index;if(index>=frames)index=frames-1u;
   const unsigned char* source=file_data+data_at+index*align;
   short left=sample_at(source,bits),right=channels==2u?sample_at(source+(bits/8u),bits):left;
   unsigned int out=i*4u;unsigned short l=(unsigned short)left,r=(unsigned short)right;
   pcm_data[out]=(unsigned char)l;pcm_data[out+1u]=(unsigned char)(l>>8);
   pcm_data[out+2u]=(unsigned char)r;pcm_data[out+3u]=(unsigned char)(r>>8);
   fraction+=step;source_index+=fraction>>16;fraction&=0xFFFFu;
  }
  if(!api->audio_play_pcm||api->audio_play_pcm(pcm_data,count*4u,48000u,2u)!=0){
   api->puts("KIXWAV_PCM_ERROR\n");return 0;
  }
  done+=count;
 }
 api->puts("KIXWAV_PCM_COMPLETE\n");return 1;
}
void _start(const KixProgramAPI* api){
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||!api->gui_poll_key||!api->sleep||!api->file_list||!api->file_read||!api->audio_play_pcm)return;
 frame=(unsigned char*)api->alloc(W*H*3u);file_data=(unsigned char*)api->alloc(FILE_CAP);pcm_data=(unsigned char*)api->alloc(PCM_CHUNK_BYTES);
 if(!frame||!file_data||!pcm_data){if(pcm_data)api->free(pcm_data);if(file_data)api->free(file_data);if(frame)api->free(frame);return;}
 unsigned int win=api->gui_open("KIX WAV Player - AC97 PCM");
 if(!win){api->free(pcm_data);api->free(file_data);api->free(frame);return;}
 refresh(api);api->puts("KIXWAV_RING3_READY\n");int done=0;draw("SELECT A WAV FILE");(void)api->gui_blit(win,frame,W,H);
 while(!done){
  int key=api->gui_poll_key(win);
  if(key==27)done=1;
  else if(key=='r'||key=='R'){refresh(api);status_text="FILE LIST REFRESHED";}
  else if(key==KIX_KEY_UP){if(selected) --selected;}
  else if(key==KIX_KEY_DOWN){if(selected+1u<file_count)++selected;}
  else if(key=='\n'||key=='\r'){
   if(file_count){status_text="DECODING / PLAYING PCM WAV";draw(status_text);(void)api->gui_blit(win,frame,W,H);
    if(play_file(api,entries[selected].name))status_text="PLAYBACK COMPLETE";else status_text="UNSUPPORTED WAV OR PCM ERROR";
   }
  }
  if(key>=0){draw(status_text);(void)api->gui_blit(win,frame,W,H);}
  api->sleep(1u);
 }
 (void)api->gui_close(win);api->free(pcm_data);api->free(file_data);api->free(frame);api->puts("KIXWAV_DONE\n");
}
