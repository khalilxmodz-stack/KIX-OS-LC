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
static int modified=0,holyC_mode=0;
static char status[64];
static int save(const KixProgramAPI* api);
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
static int ends_hc(const char* name){
 unsigned int n=0;while(name[n])++n;if(n<3u||name[n-3u]!='.')return 0;
 char a=name[n-2u],b=name[n-1u];
 if(a>='a'&&a<='z')a=(char)(a-'a'+'A');
 if(b>='a'&&b<='z')b=(char)(b-'a'+'A');
 return a=='H'&&b=='C';
}
static int word_char(char c){return(c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_';}
static int token_is(unsigned int first,unsigned int last,const char* word){
 unsigned int i=0;while(word[i]&&first+i<last){
  char a=document[first+i],b=word[i];
  if(a>='a'&&a<='z')a=(char)(a-'a'+'A');
  if(b>='a'&&b<='z')b=(char)(b-'a'+'A');
  if(a!=b)return 0;++i;
 }
 return word[i]==0&&first+i==last;
}
static unsigned int holyC_color(unsigned int position){
 if(!holyC_mode||position>=length)return 0xDCE8F2u;
 unsigned int line=line_start(position),end=line_end(position);
 for(unsigned int i=0;i+1u<=position&&i+1u<length;++i){
  if(document[i]=='/'&&document[i+1u]=='/'&&position>=i){
   unsigned int newline=i;while(newline<length&&document[newline]!='\n')++newline;
   if(position<newline)return 0x78C98Du;
  }
  if(document[i]=='/'&&document[i+1u]=='*'&&position>=i){
   unsigned int close=i+2u;while(close+1u<length&&!(document[close]=='*'&&document[close+1u]=='/'))++close;
   if(close+1u>=length||position<close+2u)return 0x78C98Du;
   i=close+1u;
  }
 }
 int quoted=0;char quote=0;
 for(unsigned int i=line;i<=position;++i){
  if((document[i]=='"'||document[i]=='\'')&&(i==line||document[i-1u]!='\\')){
   if(!quoted){quoted=1;quote=document[i];}else if(document[i]==quote)quoted=0;
  }
 }
 if(quoted)return 0x9EDB9Bu;
 if(!word_char(document[position])){
  if(document[position]>='0'&&document[position]<='9')return 0xE6B86Cu;
  if(document[position]=='+'||document[position]=='-'||document[position]=='*'||document[position]=='/'||
     document[position]=='='||document[position]=='<'||document[position]=='>'||
     document[position]=='&'||document[position]=='|')return 0x77DFFFu;
  return 0xDCE8F2u;
 }
 unsigned int first=position,last=position+1u;
 while(first>line&&word_char(document[first-1u]))--first;
 while(last<end&&word_char(document[last]))++last;
 if(document[first]>='0'&&document[first]<='9')return 0xE6B86Cu;
 static const char* types[]={"U0","U8","U16","U32","U64","I8","I16","I32","I64","F32","F64","BOOL","CHAR","CLASS","STRUCT","UNION","ENUM",""};
 static const char* keywords[]={"IF","ELSE","WHILE","FOR","SWITCH","CASE","DEFAULT","BREAK","CONTINUE","RETURN","GOTO","TRY","CATCH",""};
 static const char* builtins[]={"PRINT","PUTCHAR","PUTS","SLEEP","YIELD","MALLOC","FREE","MEMSET","MEMCPY","STRLEN",""};
 for(unsigned int i=0;types[i][0];++i)if(token_is(first,last,types[i]))return 0xC5A4FFu;
 for(unsigned int i=0;keywords[i][0];++i)if(token_is(first,last,keywords[i]))return 0x77DFFFu;
 for(unsigned int i=0;builtins[i][0];++i)if(token_is(first,last,builtins[i]))return 0xFFD27Au;
 if(last<end&&document[last]=='(')return 0x8CCBFFu;
 return 0xDCE8F2u;
}
static void set_status(const char* value){
 unsigned int i=0;while(value[i]&&i+1u<sizeof(status)){status[i]=value[i];++i;}status[i]=0;
}
static void run_holyC(const KixProgramAPI* api){
 if(!holyC_mode||!api->file_write||!api->program_spawn){set_status("RUN IS FOR .HC FILES");return;}
 if(!save(api)){set_status("SAVE FAILED - RUN CANCELLED");return;}
 unsigned int n=0;while(filename[n])++n;
 if(api->file_write("HCPATH.TXT",(const unsigned char*)filename,n)!=0){set_status("CANNOT SELECT HOLYC SOURCE");return;}
 if(api->program_spawn("HOLYC.KX"))set_status("HOLYC COMPILER STARTED");
 else set_status("COMPILER START FAILED");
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
 n=0;if(api->file_read(filename,(unsigned char*)document,CAP-1u,&n)!=0){holyC_mode=ends_hc(filename);return 1;}
 if(n>=CAP)return 0;length=n;document[length]=0;holyC_mode=ends_hc(filename);return 1;
}
static int save(const KixProgramAPI* api){
 if(!api->file_write||api->file_write(filename,(const unsigned char*)document,length)!=0)return 0;
 modified=0;api->puts("KIXNANO_SAVE_PASS\n");return 1;
}
static void draw(void){
 kixui_rect(frame,W,H,0,0,W,H,7,10,20);kixui_rect(frame,W,H,0,0,W,22,13,49,74);
 kixui_text(frame,W,H,8,7,holyC_mode?"KIX NANO / HOLYC":"KIX NANO - RING 3",157,226,255);
 kixui_text(frame,W,H,108,7,filename,184,215,232);
 if(holyC_mode){kixui_rect(frame,W,H,264,2,50,17,26,87,116);kixui_text(frame,W,H,273,8,"RUN",255,255,255);}
 unsigned int line=0,at=0,current=line_number(cursor);const unsigned int visible=18u;
 if(current<top_line)top_line=current;else if(current>=top_line+visible)top_line=current-visible+1u;
 while(at<length&&line<top_line){if(document[at++]=='\n')++line;}
 for(unsigned int row=0;row<visible&&at<=length;++row){
  unsigned int start=at,n=0;char text[49];while(at<length&&document[at]!='\n'&&n<48u){unsigned char c=(unsigned char)document[at];unsigned int bytes=c<0x80u?1u:(c<0xE0u?2u:(c<0xF0u?3u:4u));if(n+bytes>48u)break;for(unsigned int j=0;j<bytes&&at<length&&document[at]!='\n';++j)text[n++]=document[at++];}text[n]=0;
  if(line==current)kixui_rect(frame,W,H,0,25+(int)row*10,320,10,13,28,43);
  kixui_number(frame,W,H,4,26+(int)row*10,line+1u,85,135,165);
  if(holyC_mode){
   unsigned int draw_at=start;
   while(draw_at<at){
    char one[2]={document[draw_at],0};unsigned int color=holyC_color(draw_at);
    kixui_text(frame,W,H,28+(int)(draw_at-start)*4,26+(int)row*10,one,
     (unsigned char)(color>>16),(unsigned char)(color>>8),(unsigned char)color);
    ++draw_at;
   }
  }else{kixui_text(frame,W,H,28,26+(int)row*10,text,220,232,242);}
  if(line==current){unsigned int col=codepoint_column(start,cursor);if(col>48u)col=48u;kixui_rect(frame,W,H,28+(int)col*5,25+(int)row*10,1,9,100,220,255);}
  if(at>=length)break;if(document[at]=='\n')++at;++line;
 }
 kixui_rect(frame,W,H,0,216,320,24,9,21,34);
 kixui_text(frame,W,H,7,220,"CTRL+S SAVE  CTRL+Q EXIT",140,211,235);
 kixui_text(frame,W,H,7,231,status[0]?status:(modified?"MODIFIED - CTRL+S SAVE":"ARROWS MOVE  ENTER NEW LINE  BACKSPACE"),
  status[0]?255:(modified?255:138),status[0]?190:(modified?190:211),status[0]?160:235);
}
void _start(const KixProgramAPI* api){
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||!api->gui_poll_key||!api->file_read||!api->sleep)return;
 frame=(unsigned char*)api->alloc(W*H*3u);if(!frame)return;
 if(!load(api)){api->free(frame);return;}
 unsigned int win=api->gui_open("KIX Nano - Ring 3");if(!win){api->free(frame);return;}
 api->puts("KIXNANO_RING3_READY\n");int done=0;unsigned int previous_buttons=0;draw();(void)api->gui_blit(win,frame,W,H);
 while(!done){
  int key=api->gui_poll_key(win);
  unsigned int mx=0,my=0,buttons=0;
  if(holyC_mode&&api->gui_poll_mouse&&api->gui_poll_mouse(win,&mx,&my,&buttons)==0){
   if((buttons&1u)&&!(previous_buttons&1u)&&mx>=264u&&mx<316u&&my<21u)run_holyC(api);
   previous_buttons=buttons;
  }
  if(key==27||key==17){done=1;}
  else if(key==19){if(save(api)){set_status("SAVED");}else api->puts("KIXNANO_SAVE_FAIL\n");}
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
  if(key>=0||status[0]){draw();(void)api->gui_blit(win,frame,W,H);}
  api->sleep(1u);
 }
 (void)api->gui_close(win);api->free(frame);api->puts("KIXNANO_DONE\n");
}

#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
