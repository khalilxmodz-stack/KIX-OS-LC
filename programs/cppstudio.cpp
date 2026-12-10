#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#include "kix_cpp_runtime.hpp"
#include "kix_ui.h"
#define W 320u
#define H 240u
#define CAP 8192u
static unsigned char* frame;
static char source[CAP];
static unsigned int length=0,cursor=0,scroll_line=0;
static char filename[13]="MAIN.CPP";
static unsigned int line_start(unsigned int p){while(p&&source[p-1u]!='\n')--p;return p;}
static unsigned int line_end(unsigned int p){while(p<length&&source[p]!='\n')++p;return p;}
static unsigned int line_number(unsigned int p){unsigned int n=0;for(unsigned int i=0;i<p;++i)if(source[i]=='\n')++n;return n;}
static int utf8_cont(unsigned char c){return (c&0xC0u)==0x80u;}
static unsigned int codepoint_column(unsigned int start,unsigned int end){unsigned int n=0;for(unsigned int i=start;i<end;++i)if(!utf8_cont((unsigned char)source[i]))++n;return n;}
static unsigned int byte_for_column(unsigned int start,unsigned int end,unsigned int wanted){unsigned int n=0;for(unsigned int i=start;i<end;++i)if(!utf8_cont((unsigned char)source[i])){if(n==wanted)return i;++n;}return end;}
static void defaults(void){
 static const char cpp_sample[]="#include \"kix_program.h\"\nextern \"C\" void _start(const KixProgramAPI* api) {\n    api->puts(\"KIX embedded C++: PASS\\n\");\n}\n";
 static const char c_sample[]="#include \"kix_program.h\"\nvoid _start(const KixProgramAPI* api) {\n    api->puts(\"KIX embedded C: PASS\\n\");\n}\n";
const char* sample=filename[6]==0?c_sample:cpp_sample;
 length=0;while(sample[length]&&length+1u<CAP){source[length]=sample[length];++length;}source[length]=0;cursor=0;scroll_line=0;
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
static void insert_codepoint(unsigned int cp){
 unsigned char b[4];unsigned int n=0;
 if(cp<0x80u){insert_char((char)cp);return;}
 if(cp<=0x7FFu){b[0]=(unsigned char)(0xC0u|(cp>>6));b[1]=(unsigned char)(0x80u|(cp&63u));n=2u;}
 else if(cp<=0xFFFFu&&!(cp>=0xD800u&&cp<=0xDFFFu)){b[0]=(unsigned char)(0xE0u|(cp>>12));b[1]=(unsigned char)(0x80u|((cp>>6)&63u));b[2]=(unsigned char)(0x80u|(cp&63u));n=3u;}
 else if(cp<=0x10FFFFu){b[0]=(unsigned char)(0xF0u|(cp>>18));b[1]=(unsigned char)(0x80u|((cp>>12)&63u));b[2]=(unsigned char)(0x80u|((cp>>6)&63u));b[3]=(unsigned char)(0x80u|(cp&63u));n=4u;}
 if(n&&length+n<CAP)for(unsigned int i=0;i<n;++i)insert_char((char)b[i]);
}
static void move_left(void){if(!cursor)return;--cursor;while(cursor&&utf8_cont((unsigned char)source[cursor]))--cursor;}
static void move_right(void){if(cursor>=length)return;++cursor;while(cursor<length&&utf8_cont((unsigned char)source[cursor]))++cursor;}
static void erase_before(void){
 if(!cursor)return;unsigned int first=cursor-1u;while(first&&utf8_cont((unsigned char)source[first]))--first;
 unsigned int removed=cursor-first;for(unsigned int i=first;i+removed<length;++i)source[i]=source[i+removed];length-=removed;cursor=first;source[length]=0;
}
static void erase_at(void){
 if(cursor>=length)return;unsigned int end=cursor+1u;while(end<length&&utf8_cont((unsigned char)source[end]))++end;
 unsigned int removed=end-cursor;for(unsigned int i=cursor;i+removed<length;++i)source[i]=source[i+removed];length-=removed;source[length]=0;
}
static void move_vertical(int direction){
 unsigned int start=line_start(cursor),column=codepoint_column(start,cursor),end;
 if(direction<0){if(!start)return;end=start-1u;unsigned int previous=line_start(end);cursor=byte_for_column(previous,end,column);}
 else{end=line_end(cursor);if(end>=length)return;unsigned int next=end+1u,next_end=line_end(next);cursor=byte_for_column(next,next_end,column);}
}
static void draw_editor(void){
 kixui_rect(frame,W,H,0,0,W,H,7,14,25);kixui_rect(frame,W,H,0,0,W,21,13,48,72);
 kixui_text(frame,W,H,8,7,"KIX C/C++ STUDIO",160,226,255);kixui_text(frame,W,H,208,7,filename,180,215,230);
 unsigned int line=0,at=0,current_line=line_number(cursor),visible=18;
 if(current_line<scroll_line)scroll_line=current_line;else if(current_line>=scroll_line+visible)scroll_line=current_line-visible+1u;
 while(at<length&&line<scroll_line){if(source[at++]=='\n')++line;}
 for(unsigned int row=0;row<visible&&at<=length;++row){
  unsigned int start=at,n=0;char text[49];while(at<length&&source[at]!='\n'&&n<48u){unsigned char c=(unsigned char)source[at];unsigned int bytes=c<0x80u?1u:(c<0xE0u?2u:(c<0xF0u?3u:4u));if(n+bytes>48u)break;for(unsigned int j=0;j<bytes&&at<length&&source[at]!='\n';++j)text[n++]=source[at++];}text[n]=0;
  if(line==current_line){kixui_rect(frame,W,H,0,24+(int)row*10,320,10,13,28,43);}
  kixui_number(frame,W,H,4,25+(int)row*10,line+1u,85,135,165);
  kixui_text(frame,W,H,28,25+(int)row*10,text,220,232,242);
  if(line==current_line){unsigned int col=codepoint_column(start,cursor);if(col>48u)col=48u;kixui_rect(frame,W,H,28+(int)col*5,24+(int)row*10,1,9,100,220,255);}
  if(at>=length)break;if(source[at]=='\n')++at;++line;
 }
 kixui_rect(frame,W,H,0,216,W,24,10,23,37);
 kixui_text(frame,W,H,7,220,"CTRL+S SAVE  CTRL+R COMPILE/RUN",138,211,235);
 kixui_text(frame,W,H,7,231,"TAB=4 SPACES  |  NO AUTOCOMPLETE  |  ESC EXIT",138,211,235);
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
  else if(key==15){
   if(filename[6]==0){filename[5]='C';filename[6]='P';filename[7]='P';filename[8]=0;}
   else{filename[5]='C';filename[6]=0;}
   if(!load_file(api))defaults();
   api->puts(filename[6]==0?"KIXCPP_MODE_C\n":"KIXCPP_MODE_CPP\n");
  }
  else if(key==18){
   if(!save_file(api))api->puts("KIXCPP_RUN_SAVE_FAIL\n");
   else if(!api->program_spawn||!api->file_write)api->puts("KIXCPP_RUN_UNAVAILABLE\n");
   else {
    unsigned int name_length=0;
    while(filename[name_length])++name_length;
    if(api->file_write("CCINPUT.TXT",(const unsigned char*)filename,name_length)!=0)
     api->puts("KIXCPP_RUN_FAIL\n");
    else if(api->program_spawn("KIXCC.KX"))api->puts("KIXCPP_RUN_OK\n");
    else api->puts("KIXCPP_RUN_FAIL\n");
   }
  }
else if(key==KIX_KEY_LEFT)move_left();
  else if(key==KIX_KEY_RIGHT)move_right();
  else if(key==KIX_KEY_UP)move_vertical(-1);
  else if(key==KIX_KEY_DOWN)move_vertical(1);
  else if(key==KIX_KEY_HOME)cursor=line_start(cursor);
  else if(key==KIX_KEY_END)cursor=line_end(cursor);
  else if(key==KIX_KEY_DELETE)erase_at();
  else if(key==8||key==127)erase_before();
  else if(key=='\n'||key=='\r')insert_char('\n');
  else if(key==9){insert_char(' ');insert_char(' ');insert_char(' ');insert_char(' ');}
  else if(key>=32&&key<=126)insert_char((char)key);
  else if(key>=0x80&&key<0x110000&&!(key>=KIX_KEY_UP&&key<=KIX_KEY_PAGE_DOWN))insert_codepoint((unsigned int)key);
  if(key>=0){draw_editor();(void)api->gui_blit(win,frame,W,H);}
  api->sleep(1u);
 }
 (void)api->gui_close(win);api->free(frame);api->puts("KIXCPP_EDITOR_DONE\n");
}

#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
