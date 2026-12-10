#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#include "kix_program.h"
#include "kix_ui.h"
#define W 320u
#define H 240u
#define CAP 8192u
static unsigned char* frame;
static char document[CAP],filename[13]="EDIT.TXT";
static unsigned int length=0,cursor=0,top_line=0;
static int modified=0;
static unsigned int line_start(unsigned int p){while(p&&document[p-1u]!='\n')--p;return p;}
static unsigned int line_end(unsigned int p){while(p<length&&document[p]!='\n')++p;return p;}
static unsigned int line_number(unsigned int p){unsigned int n=0;for(unsigned int i=0;i<p;++i)if(document[i]=='\n')++n;return n;}
static int utf8_cont(unsigned char c){return (c&0xC0u)==0x80u;}
static unsigned int codepoint_column(unsigned int start,unsigned int end){unsigned int n=0;for(unsigned int i=start;i<end;++i)if(!utf8_cont((unsigned char)document[i]))++n;return n;}
static unsigned int byte_for_column(unsigned int start,unsigned int end,unsigned int wanted){unsigned int n=0;for(unsigned int i=start;i<end;++i)if(!utf8_cont((unsigned char)document[i])){if(n==wanted)return i;++n;}return end;}
static void vertical(int direction){
 unsigned int start=line_start(cursor),column=codepoint_column(start,cursor),end;
 if(direction<0){if(!start)return;end=start-1u;unsigned int prev=line_start(end);cursor=byte_for_column(prev,end,column);}
 else{end=line_end(cursor);if(end>=length)return;unsigned int next=end+1u,next_end=line_end(next);cursor=byte_for_column(next,next_end,column);}
}
static void insert(char c){
 if(length+1u>=CAP)return;for(unsigned int i=length+1u;i>cursor;--i)document[i]=document[i-1u];
 document[cursor++]=c;++length;document[length]=0;modified=1;
}
static void insert_codepoint(unsigned int cp){
 unsigned char b[4];unsigned int n=0;
 if(cp<0x80u){insert((char)cp);return;}
 if(cp<=0x7FFu){b[0]=(unsigned char)(0xC0u|(cp>>6));b[1]=(unsigned char)(0x80u|(cp&63u));n=2u;}
 else if(cp<=0xFFFFu&&!(cp>=0xD800u&&cp<=0xDFFFu)){b[0]=(unsigned char)(0xE0u|(cp>>12));b[1]=(unsigned char)(0x80u|((cp>>6)&63u));b[2]=(unsigned char)(0x80u|(cp&63u));n=3u;}
 else if(cp<=0x10FFFFu){b[0]=(unsigned char)(0xF0u|(cp>>18));b[1]=(unsigned char)(0x80u|((cp>>12)&63u));b[2]=(unsigned char)(0x80u|((cp>>6)&63u));b[3]=(unsigned char)(0x80u|(cp&63u));n=4u;}
 if(n&&length+n<CAP)for(unsigned int i=0;i<n;++i)insert((char)b[i]);
}
static void move_left(void){if(!cursor)return;--cursor;while(cursor&&utf8_cont((unsigned char)document[cursor]))--cursor;}
static void move_right(void){if(cursor>=length)return;++cursor;while(cursor<length&&utf8_cont((unsigned char)document[cursor]))++cursor;}
static void backspace(void){
 if(!cursor)return;unsigned int first=cursor-1u;while(first&&utf8_cont((unsigned char)document[first]))--first;
 unsigned int removed=cursor-first;for(unsigned int i=first;i+removed<length;++i)document[i]=document[i+removed];
 length-=removed;cursor=first;document[length]=0;modified=1;
}
static void delete_at(void){
 if(cursor>=length)return;unsigned int end=cursor+1u;while(end<length&&utf8_cont((unsigned char)document[end]))++end;
 unsigned int removed=end-cursor;for(unsigned int i=cursor;i+removed<length;++i)document[i]=document[i+removed];
 length-=removed;document[length]=0;modified=1;
}
static int load(const KixProgramAPI* api){
 unsigned char path[16];unsigned int n=0;
 if(api->file_read("NANOPATH.TXT",path,15u,&n)==0&&n>0u&&n<13u){for(unsigned int i=0;i<n;++i)filename[i]=(char)path[i];filename[n]=0;}
 n=0;if(api->file_read(filename,(unsigned char*)document,CAP-1u,&n)!=0)return 1;
 if(n>=CAP)return 0;length=n;document[length]=0;return 1;
}
static int save(const KixProgramAPI* api){
 if(!api->file_write||api->file_write(filename,(const unsigned char*)document,length)!=0)return 0;
 modified=0;api->puts("KIXNANO_SAVE_PASS\n");return 1;
}
static void draw(void){
 kixui_rect(frame,W,H,0,0,W,H,7,10,20);kixui_rect(frame,W,H,0,0,W,22,13,49,74);
 kixui_text(frame,W,H,8,7,"KIX NANO - RING 3",157,226,255);kixui_text(frame,W,H,205,7,filename,184,215,232);
 unsigned int line=0,at=0,current=line_number(cursor);const unsigned int visible=18u;
 if(current<top_line)top_line=current;else if(current>=top_line+visible)top_line=current-visible+1u;
 while(at<length&&line<top_line){if(document[at++]=='\n')++line;}
 for(unsigned int row=0;row<visible&&at<=length;++row){
  unsigned int start=at,n=0;char text[49];while(at<length&&document[at]!='\n'&&n<48u){unsigned char c=(unsigned char)document[at];unsigned int bytes=c<0x80u?1u:(c<0xE0u?2u:(c<0xF0u?3u:4u));if(n+bytes>48u)break;for(unsigned int j=0;j<bytes&&at<length&&document[at]!='\n';++j)text[n++]=document[at++];}text[n]=0;
  if(line==current)kixui_rect(frame,W,H,0,25+(int)row*10,320,10,13,28,43);
  kixui_number(frame,W,H,4,26+(int)row*10,line+1u,85,135,165);
  kixui_text(frame,W,H,28,26+(int)row*10,text,220,232,242);
  if(line==current){unsigned int col=codepoint_column(start,cursor);if(col>48u)col=48u;kixui_rect(frame,W,H,28+(int)col*5,25+(int)row*10,1,9,100,220,255);}
  if(at>=length)break;if(document[at]=='\n')++at;++line;
 }
 kixui_rect(frame,W,H,0,216,320,24,9,21,34);
 kixui_text(frame,W,H,7,220,"CTRL+S SAVE  CTRL+Q EXIT",140,211,235);
 kixui_text(frame,W,H,7,231,modified?"MODIFIED - ESC EXIT":"ARROWS MOVE  ENTER NEW LINE  BACKSPACE",modified?255:138,modified?190:211,235);
}
void _start(const KixProgramAPI* api){
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||!api->gui_poll_key||!api->file_read||!api->sleep)return;
 frame=(unsigned char*)api->alloc(W*H*3u);if(!frame)return;
 if(!load(api)){api->free(frame);return;}
 unsigned int win=api->gui_open("KIX Nano - Ring 3");if(!win){api->free(frame);return;}
 api->puts("KIXNANO_RING3_READY\n");int done=0;draw();(void)api->gui_blit(win,frame,W,H);
 while(!done){
  int key=api->gui_poll_key(win);
  if(key==27||key==17){done=1;}
  else if(key==19){if(save(api)){}else api->puts("KIXNANO_SAVE_FAIL\n");}
  else if(key==KIX_KEY_LEFT)move_left();
  else if(key==KIX_KEY_RIGHT)move_right();
  else if(key==KIX_KEY_UP)vertical(-1);
  else if(key==KIX_KEY_DOWN)vertical(1);
  else if(key==KIX_KEY_HOME)cursor=line_start(cursor);
  else if(key==KIX_KEY_END)cursor=line_end(cursor);
  else if(key==KIX_KEY_DELETE)delete_at();
  else if(key==8||key==127)backspace();
  else if(key=='\n'||key=='\r')insert('\n');
  else if(key>=32&&key<=126)insert((char)key);
  else if(key>=0x80&&key<0x110000&&!(key>=KIX_KEY_UP&&key<=KIX_KEY_PAGE_DOWN))insert_codepoint((unsigned int)key);
  if(key>=0){draw();(void)api->gui_blit(win,frame,W,H);}
  api->sleep(1u);
 }
 (void)api->gui_close(win);api->free(frame);api->puts("KIXNANO_DONE\n");
}

#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
