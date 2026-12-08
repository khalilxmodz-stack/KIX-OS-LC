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
static void vertical(int direction){
 unsigned int start=line_start(cursor),column=cursor-start,end;
 if(direction<0){if(!start)return;end=start-1u;unsigned int prev=line_start(end),n=end-prev;cursor=prev+(column<n?column:n);}
 else{end=line_end(cursor);if(end>=length)return;unsigned int next=end+1u,next_end=line_end(next),n=next_end-next;cursor=next+(column<n?column:n);}
}
static void insert(char c){
 if(length+1u>=CAP)return;for(unsigned int i=length+1u;i>cursor;--i)document[i]=document[i-1u];
 document[cursor++]=c;++length;document[length]=0;modified=1;
}
static void backspace(void){
 if(!cursor)return;for(unsigned int i=cursor;i<length;++i)document[i-1u]=document[i];
 --cursor;--length;document[length]=0;modified=1;
}
static void delete_at(void){
 if(cursor>=length)return;for(unsigned int i=cursor+1u;i<length;++i)document[i-1u]=document[i];
 --length;document[length]=0;modified=1;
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
  unsigned int start=at,n=0;char text[49];while(at<length&&document[at]!='\n'&&n<48u)text[n++]=document[at++];text[n]=0;
  if(line==current)kixui_rect(frame,W,H,0,25+(int)row*10,320,10,13,28,43);
  kixui_number(frame,W,H,4,26+(int)row*10,line+1u,85,135,165);
  kixui_text(frame,W,H,28,26+(int)row*10,text,220,232,242);
  if(line==current){unsigned int col=cursor-start;if(col>48u)col=48u;kixui_rect(frame,W,H,28+(int)col*5,25+(int)row*10,1,9,100,220,255);}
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
  else if(key==KIX_KEY_LEFT){if(cursor)--cursor;}
  else if(key==KIX_KEY_RIGHT){if(cursor<length)++cursor;}
  else if(key==KIX_KEY_UP)vertical(-1);
  else if(key==KIX_KEY_DOWN)vertical(1);
  else if(key==KIX_KEY_HOME)cursor=line_start(cursor);
  else if(key==KIX_KEY_END)cursor=line_end(cursor);
  else if(key==KIX_KEY_DELETE)delete_at();
  else if(key==8||key==127)backspace();
  else if(key=='\n'||key=='\r')insert('\n');
  else if(key>=32&&key<=126)insert((char)key);
  if(key>=0){draw();(void)api->gui_blit(win,frame,W,H);}
  api->sleep(1u);
 }
 (void)api->gui_close(win);api->free(frame);api->puts("KIXNANO_DONE\n");
}

#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
