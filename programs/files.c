#include "kix_program.h"
#include "kix_ui.h"
#define W 320u
#define H 240u
#define MAX_ENTRIES 32u
static unsigned char* frame;
static KixFileEntry entries[MAX_ENTRIES];
static unsigned int entry_count=0,selected=0;
static unsigned int previous_buttons=0;
static int dirty=1,viewing=0;
static char preview[2048];
static char status[40]="READY";
static void refresh(const KixProgramAPI* api);
static void set_status(const char* value){unsigned int i=0;while(value[i]&&i+1u<sizeof(status)){status[i]=value[i];++i;}status[i]=0;}
static int same_name(const char* a,const char* b){while(*a&&*b){char x=*a++,y=*b++;if(x>='a'&&x<='z')x=(char)(x-'a'+'A');if(y>='a'&&y<='z')y=(char)(y-'a'+'A');if(x!=y)return 0;}return *a==0&&*b==0;}
static void copy_selected(const KixProgramAPI* api,int move_source){
 if(selected>=entry_count||entries[selected].is_directory||!api->file_copy){set_status("SELECT A FILE");dirty=1;return;}
 char destination[13]={0};const char* prefix=move_source?"MOVE":"COPY";const char* name=entries[selected].name;unsigned int dot=13u;int success=0;
 for(unsigned int i=0;name[i]&&i<13u;++i)if(name[i]=='.')dot=i;
 for(unsigned int attempt=1;attempt<=999u;++attempt){destination[0]=prefix[0];destination[1]=prefix[1];destination[2]=prefix[2];destination[3]=prefix[3];
  destination[4]=(char)('0'+attempt/100u);destination[5]=(char)('0'+(attempt/10u)%10u);destination[6]=(char)('0'+attempt%10u);
  unsigned int n=7u;if(dot<13u){destination[n++]='.';for(unsigned int j=dot+1u;name[j]&&n<12u;++j)destination[n++]=name[j];}destination[n]=0;
  if(api->file_copy(name,destination,move_source)==0){success=1;break;}
 }
 refresh(api);set_status(success?(move_source?"MOVED TO NEW FILE":"COPIED TO NEW FILE"):(move_source?"MOVE FAILED":"COPY FAILED"));
 if(success){for(unsigned int i=0;i<entry_count;++i){if(same_name(entries[i].name,destination)){selected=i;break;}}}
 dirty=1;
}
static void refresh(const KixProgramAPI* api){
 entry_count=0;selected=0;
 if(!api->file_list||api->file_list(entries,MAX_ENTRIES,&entry_count)!=0){entry_count=0;status[0]='D';status[1]='I';status[2]='S';status[3]='K';status[4]=0;}
 else{status[0]='R';status[1]='E';status[2]='A';status[3]='D';status[4]='Y';status[5]=0;api->puts("KIXFILES_LIST_PASS\\n");}
 dirty=1;
}
static int has_extension(const char* name,const char* extension){
 unsigned int n=0,e=0;while(name[n])++n;while(extension[e])++e;
 if(n<e+1u||name[n-e-1u]!='.')return 0;
 for(unsigned int i=0;i<e;++i){
  char a=name[n-e+i],b=extension[i];
  if(a>='a'&&a<='z')a=(char)(a-'a'+'A');
  if(b>='a'&&b<='z')b=(char)(b-'a'+'A');
  if(a!=b)return 0;
 }
 return 1;
}
static void open_selected(const KixProgramAPI* api){
 if(selected>=entry_count)return;
 if(entries[selected].is_directory){
  if(api->dir_change(entries[selected].name)==0)refresh(api);
  else{status[0]='C';status[1]='D';status[2]=' ';status[3]='F';status[4]='A';status[5]='I';status[6]='L';status[7]=0;dirty=1;}
 }else if(has_extension(entries[selected].name,"C")||has_extension(entries[selected].name,"H")||has_extension(entries[selected].name,"TXT")){
  unsigned int n=0;while(entries[selected].name[n])++n;
  if(api->file_write("NANOPATH.TXT",(const unsigned char*)entries[selected].name,n)==0&&
     api->program_spawn&&api->program_spawn("NANO.KX"))set_status("OPENED IN NANO");
  else set_status("NANO COULD NOT OPEN FILE");
  dirty=1;
 }else{
  unsigned int n=0;if(api->file_read(entries[selected].name,(unsigned char*)preview,sizeof(preview)-1u,&n)==0){
   preview[n]=0;viewing=1;dirty=1;
  }else{status[0]='C';status[1]='A';status[2]='N';status[3]='N';status[4]='O';status[5]='T';status[6]=' ';status[7]='O';status[8]='P';status[9]='E';status[10]='N';status[11]=0;dirty=1;}
 }
}
static void action(const KixProgramAPI* api,int key){
 if(viewing){if(key==27||key=='\b'||key==KIX_KEY_LEFT){viewing=0;dirty=1;}return;}
 if(key==KIX_KEY_UP){if(selected) --selected;dirty=1;}
 else if(key==KIX_KEY_DOWN){if(selected+1u<entry_count)++selected;dirty=1;}
 else if(key=='\n')open_selected(api);
 else if(key=='\b'||key==KIX_KEY_LEFT){
  if(api->dir_change("..")==0)refresh(api);
 }
 else if(key=='r'||key=='R')refresh(api);
 else if(key=='c'||key=='C')copy_selected(api,0);
 else if(key=='v'||key=='V')copy_selected(api,1);
 else if(key=='n'||key=='N'){
  if(api->file_touch("NEWFILE.TXT")==0){api->puts("KIXFILES_CREATE_PASS\\n");status[0]='C';status[1]='R';status[2]='E';status[3]='A';status[4]='T';status[5]='E';status[6]='D';status[7]=0;}else{status[0]='F';status[1]='A';status[2]='I';status[3]='L';status[4]=0;}refresh(api);
 }
 else if(key=='m'||key=='M'){
  if(api->file_mkdir("NEWDIR")==0){status[0]='M';status[1]='K';status[2]='D';status[3]='I';status[4]='R';status[5]=0;}else{status[0]='F';status[1]='A';status[2]='I';status[3]='L';status[4]=0;}refresh(api);
 }
 else if((key=='d'||key=='D')&&selected<entry_count){
  if(api->file_remove(entries[selected].name)==0)status[0]='D',status[1]='E',status[2]='L',status[3]='E',status[4]='T',status[5]='E',status[6]='D',status[7]=0;
  else status[0]='F',status[1]='A',status[2]='I',status[3]='L',status[4]=0;
  refresh(api);
 }
}
static void draw(void){
 kixui_rect(frame,W,H,0,0,W,H,7,17,29);
 kixui_rect(frame,W,H,0,0,W,19,15,54,78);
 kixui_text(frame,W,H,7,7,"KIX FILE MANAGER RING 3",155,226,255);
 if(viewing){
  kixui_text(frame,W,H,8,29,"FILE PREVIEW  BACKSPACE TO RETURN",129,211,235);
  unsigned int x=8,y=43;for(unsigned int i=0;preview[i]&&y<219u;++i){
   char c=preview[i];if(c=='\n'){x=8;y+=8u;continue;}if(c=='\r')continue;
   if(c>=32&&c<127){char one[2]={c,0};kixui_text(frame,W,H,(int)x,(int)y,one,205,222,235);x+=5u;if(x>310u){x=8;y+=8u;}}
  }
 }else{
  kixui_text(frame,W,H,8,27,"FAT32 DIRECTORY  ENTER OPEN  BACKSPACE UP",129,211,235);
  kixui_text(frame,W,H,8,37,"TYPE NAME",127,173,197);
  unsigned int first=selected>=15u?selected-14u:0u;
  for(unsigned int row=0;row<15u&&first+row<entry_count;++row){unsigned int i=first+row;int y=48+(int)row*11;
   if(i==selected)kixui_rect(frame,W,H,5,y-2,310,10,25,57,82);
   kixui_text(frame,W,H,9,y,entries[i].is_directory?"DIR":"FILE",entries[i].is_directory?134:153,entries[i].is_directory?225:203,entries[i].is_directory?164:225);
   kixui_text(frame,W,H,39,y,entries[i].name,229,240,248);
   if(!entries[i].is_directory)kixui_number(frame,W,H,265,y,entries[i].size,145,185,209);
  }
  kixui_text(frame,W,H,8,220,"R REFRESH N NEW M MKDIR C COPY V MOVE D DEL",151,198,221);
 }
 kixui_text(frame,W,H,8,232,status,120,224,167);
}
void _start(const KixProgramAPI* api){
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||!api->gui_poll_key||!api->gui_poll_mouse||!api->file_list||!api->dir_change||!api->file_read||!api->file_touch||!api->file_mkdir||!api->file_remove||!api->sleep)return;
 frame=(unsigned char*)api->alloc(W*H*3u);if(!frame)return;
 unsigned int win=api->gui_open("KIX File Manager - Ring 3");if(!win){api->free(frame);return;}
 refresh(api);api->puts("KIXFILES_RING3_READY\n");int done=0,first=1;unsigned int x=0,y=0,b=0;
 while(!done){
  int key;while((key=api->gui_poll_key(win))!=-1){if(key==27){done=1;break;}action(api,key);}
  if(done)break;
  if(api->gui_poll_mouse(win,&x,&y,&b)==0&&(b&1u)&&!(previous_buttons&1u)){
   if(viewing){if(y<38u){viewing=0;dirty=1;}}
   else if(y>=48u&&y<213u){unsigned int first=selected>=15u?selected-14u:0u;unsigned int row=first+(y-48u)/11u;if(row<entry_count){if(selected==row)open_selected(api);else selected=row;dirty=1;}}
   else if(y>=218u){if(x<55u)refresh(api);else if(x<105u)action(api,'n');else if(x<155u)action(api,'m');else if(x<215u)action(api,'c');else if(x<265u)action(api,'v');else action(api,'d');}
  }
  previous_buttons=b;
  if(dirty||first){draw();if(api->gui_blit(win,frame,W,H)!=0)break;dirty=0;first=0;api->puts("KIXFILES_FRAME_PASS\n");}
  api->sleep(1u);
 }
 (void)api->gui_close(win);api->puts("KIXFILES_DONE\n");api->free(frame);
}
