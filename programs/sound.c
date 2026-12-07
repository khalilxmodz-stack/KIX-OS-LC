#include "kix_program.h"
#include "kix_ui.h"
#include "kix_audio.h"
#define W 320u
#define H 240u
#define MAX_NOTES 96u
#define SONG_CAP 2048u
typedef struct Note{unsigned int frequency,ticks;}Note;
static unsigned char song_data[SONG_CAP];
static Note notes[MAX_NOTES];
static unsigned char* frame;
static const Note demo_song[]={{523u,8u},{659u,8u},{784u,12u},{659u,8u},{523u,8u},{392u,12u},{440u,8u},{523u,8u},{659u,16u},{0u,4u},{659u,8u},{784u,8u},{1046u,18u}};
static void draw(const char* status){
 kixui_rect(frame,W,H,0,0,W,H,7,17,29);kixui_rect(frame,W,H,0,0,W,22,15,54,78);
 kixui_text(frame,W,H,8,8,"KIX SOUND PLAYER - PC SPEAKER",155,226,255);
 kixui_text(frame,W,H,12,40,"P PLAY SONG  T TEST TONE  S STOP",220,235,245);
 kixui_text(frame,W,H,12,58,"1 COIN  2 JUMP  3 LASER  4 ALARM",220,235,245);
 kixui_text(frame,W,H,12,76,"5 POWER  6 WIN  7 GAME OVER",220,235,245);
 kixui_text(frame,W,H,12,94,"ESC CLOSE PLAYER",220,235,245);
 kixui_text(frame,W,H,12,128,"SONG.KMS: FREQUENCY TICKS PER LINE",130,205,230);
 kixui_text(frame,W,H,12,142,"EXAMPLE: 440 8  (A4 FOR 8 TICKS)",130,205,230);
 kixui_text(frame,W,H,12,178,status,120,224,167);kixui_text(frame,W,H,12,208,"MONO PC SPEAKER - NO WAV/MP3",145,184,205);
}
static int parse_number(const unsigned char* d,unsigned int len,unsigned int* at,unsigned int* value){
 unsigned int n=0,digits=0;while(*at<len&&(d[*at]==' '||d[*at]=='\t'||d[*at]=='\r'))++*at;
 while(*at<len&&d[*at]>='0'&&d[*at]<='9'){if(n>40000u)return 0;n=n*10u+(unsigned int)(d[(*at)++]-'0');++digits;}
 if(!digits)return 0;
 *value=n;
 return 1;
}
static unsigned int load_notes(const KixProgramAPI* api){
 unsigned int len=0,at=0,count=0;if(!api->file_read||api->file_read("SONG.KMS",song_data,SONG_CAP-1u,&len)!=0||len>=SONG_CAP)return 0;
 while(at<len&&count<MAX_NOTES){
  unsigned int hz=0,ticks=0;while(at<len&&(song_data[at]==' '||song_data[at]=='\t'||song_data[at]=='\r'||song_data[at]=='\n'))++at;
  if(at<len&&song_data[at]=='#'){while(at<len&&song_data[at]!='\n')++at;continue;}if(at>=len)break;
  if(!parse_number(song_data,len,&at,&hz))return 0;
  while(at<len&&(song_data[at]==' '||song_data[at]=='\t'))++at;
  if(!parse_number(song_data,len,&at,&ticks)||(hz&&(hz<80u||hz>4000u))||!ticks||ticks>100u)return 0;
  notes[count].frequency=hz;notes[count].ticks=ticks;++count;while(at<len&&song_data[at]!='\n')++at;
 }
 return count;
}
static int play_notes(const KixProgramAPI* api,unsigned int win,unsigned int count,int* done){
 for(unsigned int i=0;i<count;++i){unsigned int hz=notes[i].frequency,ticks=notes[i].ticks;
  if(hz){if(api->speaker_tone(hz,ticks)!=0)return 0;}else (void)api->speaker_tone(0u,0u);
  unsigned int start=api->get_ticks();while((unsigned int)(api->get_ticks()-start)<ticks){
   int key=api->gui_poll_key(win);
   if(key==27){*done=1;(void)api->speaker_tone(0u,0u);return 0;}
   if(key=='s'||key=='S'){(void)api->speaker_tone(0u,0u);return 0;}
   api->sleep(1u);
  }(void)api->speaker_tone(0u,0u);
 }
 return 1;
}
void _start(const KixProgramAPI* api){
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||!api->gui_poll_key||!api->speaker_tone||!api->get_ticks||!api->sleep||!api->file_read)return;
 frame=(unsigned char*)api->alloc(W*H*3u);if(!frame)return;
 unsigned int win=api->gui_open("KIX Sound Player - PC Speaker");if(!win){api->free(frame);return;}
 api->puts("KIXSOUND_RING3_READY\n");int done=0;draw("READY - press P or T");(void)api->gui_blit(win,frame,W,H);
 while(!done){int key=api->gui_poll_key(win);
  if(key==27)done=1;
  else if(key=='t'||key=='T'){
   if(api->speaker_tone(880u,8u)==0){api->puts("KIXSOUND_TONE_PASS\n");unsigned int start=api->get_ticks();
    while((unsigned int)(api->get_ticks()-start)<8u){int stop=api->gui_poll_key(win);if(stop==27){done=1;break;}if(stop=='s'||stop=='S')break;api->sleep(1u);}
    (void)api->speaker_tone(0u,0u);
    api->puts("KIXSOUND_TONE_DONE\\n");
   }draw("TEST TONE FINISHED");(void)api->gui_blit(win,frame,W,H);
  }else if(key>='1'&&key<='7'){
   if(kixaudio_play_effect(api,(unsigned int)(key-'0'))==0)api->puts("KIXSOUND_EFFECT_PASS\n");
   draw("EFFECT FINISHED");(void)api->gui_blit(win,frame,W,H);
  }else if(key=='s'||key=='S'){(void)api->speaker_tone(0u,0u);draw("STOPPED");(void)api->gui_blit(win,frame,W,H);}
  else if(key=='p'||key=='P'){unsigned int count=load_notes(api);
   if(!count){count=(unsigned int)(sizeof(demo_song)/sizeof(demo_song[0]));for(unsigned int i=0;i<count;++i)notes[i]=demo_song[i];draw("PLAYING BUILT-IN DEMO");}
   else {draw("PLAYING SONG.KMS");}
    (void)api->gui_blit(win,frame,W,H);
   if(play_notes(api,win,count,&done))api->puts("KIXSOUND_PLAY_PASS\n");else api->puts("KIXSOUND_PLAY_STOPPED\n");
   draw("READY - press P or T");(void)api->gui_blit(win,frame,W,H);
  }
  api->sleep(1u);
 }
 (void)api->speaker_tone(0u,0u);(void)api->gui_close(win);api->puts("KIXSOUND_DONE\n");api->free(frame);
}
