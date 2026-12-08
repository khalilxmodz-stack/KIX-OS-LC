#include "kix_program.h"
#include "kix_ui.h"
#define W 320u
#define H 240u
#define DOC_MAX 4096u
static unsigned char* frame;
static char source[DOC_MAX+1u],plain[DOC_MAX+1u],filename[16];
static unsigned int plain_length=0,scroll=0;
static void add_char(char ch){
 if(ch=='\r'||plain_length>=DOC_MAX-2u)return;
 if(ch=='\n'){if(plain_length&&plain[plain_length-1u]=='\n')return;plain[plain_length++]='\n';return;}
 if(ch==' '&&plain_length&&(plain[plain_length-1u]==' '||plain[plain_length-1u]=='\n'))return;
 plain[plain_length++]=ch;plain[plain_length]=0;
}
static int starts(const char* p,const char* s){while(*s){char a=*p++,b=*s++;if(a>='A'&&a<='Z')a=(char)(a-'A'+'a');if(b>='A'&&b<='Z')b=(char)(b-'A'+'a');if(a!=b)return 0;}return 1;}
static void convert(void){
 plain_length=0;plain[0]=0;int ignore=0;
 for(unsigned int i=0;source[i]&&plain_length<DOC_MAX-2u;){
  if(source[i]=='<'){
   ++i;int closing=0;if(source[i]=='/'){closing=1;++i;}
   char tag[20];unsigned int n=0;
   while(source[i]&&source[i]!='>'&&source[i]!=' '&&source[i]!='/'&&n+1u<sizeof(tag))tag[n++]=source[i++];
   tag[n]=0;while(source[i]&&source[i]!='>')++i;if(source[i]=='>')++i;
   if(!closing&&(starts(tag,"script")||starts(tag,"style")))ignore=1;
   else if(closing&&(starts(tag,"script")||starts(tag,"style")))ignore=0;
   if(ignore)continue;
   if(starts(tag,"h1")||starts(tag,"h2"))add_char('\n');
   else if(starts(tag,"p")||starts(tag,"div")||starts(tag,"br")||starts(tag,"li")||starts(tag,"hr")||starts(tag,"section")){
    if(starts(tag,"li")&&!closing){add_char('*');add_char(' ');}
    else if(closing||starts(tag,"br")||starts(tag,"hr"))add_char('\n');
   }
   continue;
  }
  if(ignore){++i;continue;}
  if(source[i]=='&'&&starts(source+i,"&amp;")){add_char('&');i+=5u;continue;}
  if(source[i]=='&'&&starts(source+i,"&lt;")){add_char('<');i+=4u;continue;}
  if(source[i]=='&'&&starts(source+i,"&gt;")){add_char('>');i+=4u;continue;}
  if(source[i]=='&'&&starts(source+i,"&nbsp;")){add_char(' ');i+=6u;continue;}
  if(source[i]=='\t')add_char(' ');
  else add_char(source[i]);
  ++i;
 }
}
static int load(const KixProgramAPI* api){
 unsigned char path[20]={0};unsigned int bytes=0;filename[0]=0;
 if(api->file_read("HTMLNAME.TXT",path,sizeof(path)-1u,&bytes)!=0||!bytes||bytes>12u)return 0;
 path[bytes]=0;for(unsigned int i=0;i<bytes&&i<15u;++i)filename[i]=(char)path[i];filename[bytes]=0;
 unsigned int length=0;if(api->file_read(filename,(unsigned char*)source,DOC_MAX,&length)!=0||length>DOC_MAX)return 0;
 source[length]=0;convert();scroll=0;return 1;
}
static unsigned int lines(void){unsigned int n=plain_length?1u:0u;for(unsigned int i=0;i<plain_length;++i)if(plain[i]=='\n')++n;return n;}
static void draw(void){
 kixui_rect(frame,W,H,0,0,W,H,7,16,28);kixui_rect(frame,W,H,0,0,W,20,15,55,78);
 kixui_text(frame,W,H,8,7,"KIX HTML VIEWER / RING 3",155,226,255);
 kixui_text(frame,W,H,8,26,filename,145,208,230);
 unsigned int line=0,shown=0;char row[64];unsigned int at=0;
 for(unsigned int i=0;i<=plain_length&&shown<22u;++i){
  if(i==plain_length||plain[i]=='\n'||at>=60u){
   row[at]=0;if(line>=scroll){kixui_text(frame,W,H,8,45+(int)shown*8,row,220,237,246);++shown;}++line;at=0;
  }else row[at++]=plain[i];
 }
 kixui_text(frame,W,H,8,226,"UP/DOWN SCROLL  R RELOAD  ESC CLOSE",127,204,228);
 kixui_number(frame,W,H,280,226,lines(),120,178,205);
}
void _start(const KixProgramAPI* api){
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||!api->gui_poll_key||!api->sleep||!api->file_read)return;
 frame=(unsigned char*)api->alloc(W*H*3u);if(!frame)return;
 unsigned int win=api->gui_open("HTML Viewer - Ring 3");if(!win){api->free(frame);return;}
 api->puts("KIXHTML_RING3_READY\n");
 if(load(api))api->puts("KIXHTML_RING3_LOAD_PASS\n");
 else api->puts("KIXHTML_RING3_LOAD_FAIL\n");
 int done=0;draw();(void)api->gui_blit(win,frame,W,H);
 while(!done){
  int key=api->gui_poll_key(win);
  if(key==27)done=1;
  else if(key==KIX_KEY_UP&&scroll)--scroll;
  else if(key==KIX_KEY_DOWN&&scroll+22u<lines())++scroll;
  else if(key==KIX_KEY_PAGE_UP)scroll=scroll>20u?scroll-20u:0u;
  else if(key==KIX_KEY_PAGE_DOWN){scroll+=20u;if(scroll+22u>lines())scroll=lines()>22u?lines()-22u:0u;}
  else if(key=='r'||key=='R'){if(load(api))api->puts("KIXHTML_RING3_RELOAD_PASS\n");}
  if(key>=0){draw();(void)api->gui_blit(win,frame,W,H);}
  api->sleep(2u);
 }
 (void)api->gui_close(win);api->free(frame);api->puts("KIXHTML_RING3_DONE\n");
}