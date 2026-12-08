#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#include "kix_cpp_runtime.hpp"
#include "kix_ui.h"
#define W 320u
#define H 240u
#define CAP 2048u
static unsigned char* frame;
static char source[CAP];
static unsigned int length=0,cursor=0,scroll_line=0;
static const char* filename="MAIN.CPP";
static unsigned int line_start(unsigned int p){while(p&&source[p-1u]!='\n')--p;return p;}
static unsigned int line_end(unsigned int p){while(p<length&&source[p]!='\n')++p;return p;}
static unsigned int line_number(unsigned int p){unsigned int n=0;for(unsigned int i=0;i<p;++i)if(source[i]=='\n')++n;return n;}
static void defaults(void){
 static const char sample[]="#include <kix_cpp_runtime.hpp>\nvoid game_start(){\n    kix::Vector<int> scores;\n    scores.push_back(100);\n    kix::print(\"Hello from KIX C++ runtime!\\n\");\n}\n";
 length=(unsigned int)sizeof(sample)-1u;for(unsigned int i=0;i<length;++i)source[i]=sample[i];source[length]=0;cursor=0;
}
static int load_file(const KixProgramAPI* api){
 unsigned int n=0;if(!api->file_read||api->file_read(filename,(unsigned char*)source,CAP-1u,&n)!=0||n>=CAP)return 0;
 length=n;source[length]=0;cursor=0;scroll_line=0;return 1;
}
static int save_file(const KixProgramAPI* api){
 return api->file_write&&api->file_write(filename,(const unsigned char*)source,length)==0;
}
static void insert_char(char ch){
 if(length+1u>=CAP)return;for(unsigned int i=length+1u;i>cursor;--i)source[i]=source[i-1u];source[cursor++]=ch;++length;
}
static void erase_before(void){
 if(!cursor)return;for(unsigned int i=cursor;i<length;++i)source[i-1u]=source[i];--cursor;--length;source[length]=0;
}
static void erase_at(void){
 if(cursor>=length)return;for(unsigned int i=cursor+1u;i<length;++i)source[i-1u]=source[i];--length;source[length]=0;
}
static void move_vertical(int direction){
 unsigned int start=line_start(cursor),column=cursor-start,end;
 if(direction<0){if(!start)return;end=start-1u;unsigned int previous=line_start(end),n=end-previous;cursor=previous+(column<n?column:n);}
 else{end=line_end(cursor);if(end>=length)return;unsigned int next=end+1u,next_end=line_end(next),n=next_end-next;cursor=next+(column<n?column:n);}
}
static void draw_editor(void){
 kixui_rect(frame,W,H,0,0,W,H,7,14,25);kixui_rect(frame,W,H,0,0,W,21,13,48,72);
 kixui_text(frame,W,H,8,7,"KIX C++ STUDIO",160,226,255);kixui_text(frame,W,H,208,7,filename,180,215,230);
 unsigned int line=0,at=0,current_line=line_number(cursor),visible=18;
 if(current_line<scroll_line)scroll_line=current_line;else if(current_line>=scroll_line+visible)scroll_line=current_line-visible+1u;
 while(at<length&&line<scroll_line){if(source[at++]=='\n')++line;}
 for(unsigned int row=0;row<visible&&at<=length;++row){
  unsigned int start=at,n=0;char text[49];while(at<length&&source[at]!='\n'&&n<48u)text[n++]=source[at++];text[n]=0;
  if(line==current_line){kixui_rect(frame,W,H,0,24+(int)row*10,320,10,13,28,43);}
  kixui_number(frame,W,H,4,25+(int)row*10,line+1u,85,135,165);
  kixui_text(frame,W,H,28,25+(int)row*10,text,220,232,242);
  if(line==current_line){unsigned int col=cursor-start;if(col>48u)col=48u;kixui_rect(frame,W,H,28+(int)col*5,24+(int)row*10,1,9,100,220,255);}
  if(at>=length)break;if(source[at]=='\n')++at;++line;
 }
 kixui_rect(frame,W,H,0,216,W,24,10,23,37);
 kixui_text(frame,W,H,7,220,"CTRL+S SAVE  CTRL+Q EXIT  ESC EXIT",138,211,235);
 kixui_text(frame,W,H,7,231,"ARROWS MOVE  ENTER NEW LINE  BACKSPACE DELETE",138,211,235);
}
void _start(const KixProgramAPI* api){
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||!api->gui_poll_key||!api->sleep)return;
 kix::initialize(api);kix::Vector<int> runtime_test;if(!runtime_test.push_back(7))return;
 frame=(unsigned char*)api->alloc(W*H*3u);if(!frame)return;
 if(!load_file(api))defaults();
 unsigned int win=api->gui_open("KIX C++ Studio - Ring 3");if(!win){api->free(frame);return;}
 api->puts("KIXCPP_EDITOR_READY\n");int done=0;draw_editor();(void)api->gui_blit(win,frame,W,H);
 while(!done){
  int key=api->gui_poll_key(win);
  if(key==27||key==17)done=1;
  else if(key==19){if(save_file(api))api->puts("KIXCPP_EDITOR_SAVE_PASS\n");else api->puts("KIXCPP_EDITOR_SAVE_FAIL\n");}
  else if(key==KIX_KEY_LEFT){if(cursor)--cursor;}
  else if(key==KIX_KEY_RIGHT){if(cursor<length)++cursor;}
  else if(key==KIX_KEY_UP)move_vertical(-1);
  else if(key==KIX_KEY_DOWN)move_vertical(1);
  else if(key==KIX_KEY_HOME)cursor=line_start(cursor);
  else if(key==KIX_KEY_END)cursor=line_end(cursor);
  else if(key==KIX_KEY_DELETE)erase_at();
  else if(key==8||key==127)erase_before();
  else if(key=='\n'||key=='\r')insert_char('\n');
  else if(key>=32&&key<=126)insert_char((char)key);
  if(key>=0){draw_editor();(void)api->gui_blit(win,frame,W,H);}
  api->sleep(1u);
 }
 (void)api->gui_close(win);api->free(frame);api->puts("KIXCPP_EDITOR_DONE\n");
}

#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
