#include "kixgl.h"
#include "kix_ui.h"
#include "kix_audio.h"
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#define W 320u
#define H 240u
#define SRC_CAP 2048u
#define LINE_CAP 112u
#define MAX_OBJECTS 12u
#define MAX_FILES 24u
#define OBJ_CUBE 1
#define OBJ_PYRAMID 2
typedef struct KglObject {int kind,x,y,z,size,r,g,b;} KglObject;
static KixGLContext gl;
static char source[SRC_CAP],filename[13]="DEMO.KGL",file_names[MAX_FILES][13];
static KglObject objects[MAX_OBJECTS];
static unsigned int source_length=0,cursor=0,file_count=0,frame_number=0,object_count=0;
static int bg_r=12,bg_g=22,bg_b=38,camera_x=0,camera_y=0,camera_z=-250,camera_yaw=0,camera_pitch=0,camera_zoom=180;
static int light_x=55,light_y=90,light_z=120,light_power=220,ambient=48,spin_x=0,spin_y=1,spin_z=0;
static int user_x=0,user_y=0,user_z=0,user_yaw=0,user_pitch=0;
static const char* editor_status="READY";
static int clampi(int v,int lo,int hi){return v<lo?lo:(v>hi?hi:v);}
static int same_word(const char* a,const char* b){while(*a&&*b){char x=*a++,y=*b++;if(x>='a'&&x<='z')x-=32;if(y>='a'&&y<='z')y-=32;if(x!=y)return 0;}return *a==0&&*b==0;}
static void copy_name(char* out,const char* in){unsigned int i=0;for(;i<12&&in[i];++i)out[i]=in[i];out[i]=0;}
static int is_kgl(const char* s){unsigned int n=0;while(s[n])++n;if(n<5||s[n-4]!='.')return 0;char a=s[n-3],b=s[n-2],c=s[n-1];if(a>='a'&&a<='z')a-=32;if(b>='a'&&b<='z')b-=32;if(c>='a'&&c<='z')c-=32;return a=='K'&&b=='G'&&c=='L';}
static void refresh_files(const KixProgramAPI* api){KixFileEntry e[48];unsigned int n=0;file_count=0;if(!api->file_list||api->file_list(e,48,&n)!=0)return;for(unsigned int i=0;i<n&&file_count<MAX_FILES;++i)if(!e[i].is_directory&&is_kgl(e[i].name))copy_name(file_names[file_count++],e[i].name);}
static int load_named(const KixProgramAPI* api,const char* name){unsigned int n=0;if(!api->file_read||api->file_read(name,(unsigned char*)source,SRC_CAP-1,&n)!=0||n>=SRC_CAP)return 0;source_length=n;source[n]=0;cursor=0;copy_name(filename,name);editor_status="FILE LOADED";return 1;}
static void default_source(void){static const char demo[]="KGL 1\nCLEAR 12 22 38\nCAMERA 0 0 -250 0 0 180\nLIGHT 55 90 120 220\nAMBIENT 48\nSPIN 0 1 0\nCUBE 0 0 20 66 75 185 250\nPYRAMID 112 -8 28 42 245 160 72\nSOUND 1\n";source_length=sizeof(demo)-1;for(unsigned int i=0;i<source_length;++i)source[i]=demo[i];source[source_length]=0;cursor=0;copy_name(filename,"DEMO.KGL");}
static int read_word(char** p,char* out,unsigned int cap){unsigned int n=0;while(**p==' '||**p=='\t')++*p;if(!**p)return 0;while(**p&&**p!=' '&&**p!='\t'&&**p!='\r'){char c=*(*p)++;if(c>='a'&&c<='z')c-=32;if(n+1>=cap)return -1;out[n++]=c;}out[n]=0;return 1;}
static int read_int(char** p,int* out){unsigned int n=0;int sign=1,seen=0;while(**p==' '||**p=='\t')++*p;if(**p=='-'){sign=-1;++*p;}else if(**p=='+')++*p;while(**p>='0'&&**p<='9'){unsigned int d=(unsigned int)(*(*p)++-'0');if(n>100000u)return 0;n=n*10u+d;seen=1;}if(!seen)return 0;*out=(int)n*sign;return 1;}
static int read_values(char** p,int* v,unsigned int n){for(unsigned int i=0;i<n;++i)if(!read_int(p,&v[i]))return 0;return 1;}
static int parse_script(const KixProgramAPI* api){
 unsigned int at=0;int effect=0,tone_hz=0,tone_ticks=0;object_count=0;frame_number=0;
 bg_r=12;bg_g=22;bg_b=38;camera_x=0;camera_y=0;camera_z=-250;camera_yaw=0;camera_pitch=0;camera_zoom=180;light_x=55;light_y=90;light_z=120;light_power=220;ambient=48;spin_x=0;spin_y=1;spin_z=0;
 while(at<source_length){char line[LINE_CAP],word[20];unsigned int n=0;while(at<source_length&&source[at]!='\n'){if(n+1>=LINE_CAP)return 0;line[n++]=source[at++];}if(at<source_length)++at;line[n]=0;char* p=line;while(*p==' '||*p=='\t')++p;if(!*p||*p=='#')continue;if(read_word(&p,word,sizeof(word))<=0)return 0;int v[7]={0};
  if(same_word(word,"KGL"))continue;
  if(same_word(word,"CLEAR")){if(!read_values(&p,v,3))return 0;bg_r=clampi(v[0],0,255);bg_g=clampi(v[1],0,255);bg_b=clampi(v[2],0,255);}
  else if(same_word(word,"CAMERA")){if(!read_values(&p,v,6))return 0;camera_x=clampi(v[0],-400,400);camera_y=clampi(v[1],-400,400);camera_z=clampi(v[2],-600,200);camera_yaw=clampi(v[3],-360,360);camera_pitch=clampi(v[4],-85,85);camera_zoom=clampi(v[5],80,360);}
  else if(same_word(word,"LIGHT")){if(!read_values(&p,v,4))return 0;light_x=clampi(v[0],-300,300);light_y=clampi(v[1],-300,300);light_z=clampi(v[2],-300,300);light_power=clampi(v[3],0,255);}
  else if(same_word(word,"AMBIENT")){if(!read_values(&p,v,1))return 0;ambient=clampi(v[0],0,255);}
  else if(same_word(word,"SPIN")){if(!read_values(&p,v,3))return 0;spin_x=clampi(v[0],-8,8);spin_y=clampi(v[1],-8,8);spin_z=clampi(v[2],-8,8);}
  else if(same_word(word,"CUBE")||same_word(word,"PYRAMID")){if(object_count>=MAX_OBJECTS||!read_values(&p,v,7))return 0;KglObject* o=&objects[object_count++];o->kind=same_word(word,"CUBE")?OBJ_CUBE:OBJ_PYRAMID;o->x=clampi(v[0],-220,220);o->y=clampi(v[1],-180,180);o->z=clampi(v[2],-180,220);o->size=clampi(v[3],8,100);o->r=clampi(v[4],0,255);o->g=clampi(v[5],0,255);o->b=clampi(v[6],0,255);}
  else if(same_word(word,"SOUND")){if(!read_values(&p,v,1))return 0;effect=clampi(v[0],0,7);}
  else if(same_word(word,"TONE")){if(!read_values(&p,v,2))return 0;tone_hz=v[0];tone_ticks=v[1];}
  else return 0;
 }
 if(!object_count)return 0;
 if(effect&&kixaudio_play_effect(api,(unsigned int)effect)==0)api->puts("KIXGL_DEVGAMES_AUDIO_PASS\n");
 if(tone_hz>=80&&tone_hz<=4000&&tone_ticks>=1&&tone_ticks<=300&&kixaudio_play_tone(api,(unsigned int)tone_hz,(unsigned int)tone_ticks)==0)api->puts("KIXGL_DEVGAMES_AUDIO_PASS\n");
 return 1;
}
static void tri(int x0,int y0,int z0,int x1,int y1,int z1,int x2,int y2,int z2,int r,int g,int b){kixgl_glBegin(&gl,GL_TRIANGLES);kixgl_glColor3ub(&gl,r,g,b);kixgl_glVertex3i(&gl,x0,y0,z0);kixgl_glColor3ub(&gl,clampi(r+18,0,255),clampi(g+18,0,255),clampi(b+18,0,255));kixgl_glVertex3i(&gl,x1,y1,z1);kixgl_glColor3ub(&gl,clampi(r-12,0,255),clampi(g-12,0,255),clampi(b-12,0,255));kixgl_glVertex3i(&gl,x2,y2,z2);kixgl_glEnd(&gl);}
static void draw_cube(const KglObject* o){static const signed char v[8][3]={{-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},{-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1}};static const unsigned char t[12][3]={{0,2,1},{0,3,2},{4,5,6},{4,6,7},{0,1,5},{0,5,4},{3,7,6},{3,6,2},{0,4,7},{0,7,3},{1,2,6},{1,6,5}};for(unsigned int i=0;i<12;++i){int a=t[i][0],b=t[i][1],c=t[i][2];tri(o->x+v[a][0]*o->size,o->y+v[a][1]*o->size,o->z+v[a][2]*o->size,o->x+v[b][0]*o->size,o->y+v[b][1]*o->size,o->z+v[b][2]*o->size,o->x+v[c][0]*o->size,o->y+v[c][1]*o->size,o->z+v[c][2]*o->size,clampi(o->r+(int)(i%3)*14,0,255),clampi(o->g+(int)(i%3)*10,0,255),clampi(o->b+(int)(i%3)*12,0,255));}}
static void draw_pyramid(const KglObject* o){int s=o->size,x=o->x,y=o->y,z=o->z,bx[4]={x-s,x+s,x+s,x-s},bz[4]={z-s,z-s,z+s,z+s};tri(bx[0],y+s,bz[0],bx[1],y+s,bz[1],x,y-s,z,o->r,o->g,o->b);tri(bx[1],y+s,bz[1],bx[2],y+s,bz[2],x,y-s,z,o->r,clampi(o->g+25,0,255),o->b);tri(bx[2],y+s,bz[2],bx[3],y+s,bz[3],x,y-s,z,clampi(o->r+20,0,255),o->g,o->b);tri(bx[3],y+s,bz[3],bx[0],y+s,bz[0],x,y-s,z,o->r,o->g,clampi(o->b+30,0,255));tri(bx[0],y+s,bz[0],bx[2],y+s,bz[2],bx[1],y+s,bz[1],o->r/2,o->g/2,o->b/2);tri(bx[0],y+s,bz[0],bx[3],y+s,bz[3],bx[2],y+s,bz[2],o->r/2,o->g/2,o->b/2);}
static int render_scene(void){kixgl_glClearColor(&gl,bg_r,bg_g,bg_b);kixgl_glClear(&gl,GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);gl.rotation_x=(spin_x*(int)frame_number)%360;gl.rotation_y=(spin_y*(int)frame_number)%360;gl.rotation_z=(spin_z*(int)frame_number)%360;kixglSetCamera(&gl,camera_x+user_x,camera_y+user_y,camera_z+user_z,camera_yaw+user_yaw,camera_pitch+user_pitch);kixglSetZoom(&gl,camera_zoom);kixglSetDirectionalLight(&gl,light_x,light_y,light_z,light_power);kixglSetAmbient(&gl,ambient);kixglEnableLighting(&gl,1);for(unsigned int i=0;i<object_count;++i){if(objects[i].kind==OBJ_CUBE)draw_cube(&objects[i]);else draw_pyramid(&objects[i]);}kixui_text(gl.color,W,H,5,5,"KIXGL DEVGAMES",155,226,255);kixui_text(gl.color,W,H,5,224,"E EDIT  ARROWS LOOK  WASD MOVE  1-7 SFX",150,210,225);if(!kixgl_glFlush(&gl))return 0;++frame_number;return 1;}
static unsigned int line_start(unsigned int p){while(p>0&&source[p-1]!='\n')--p;return p;}
static unsigned int line_end(unsigned int p){while(p<source_length&&source[p]!='\n')++p;return p;}
static unsigned int line_number(unsigned int p){unsigned int n=0;for(unsigned int i=0;i<p;++i)if(source[i]=='\n')++n;return n;}
static void move_vertical(int dir){unsigned int col=cursor-line_start(cursor),start=line_start(cursor),end;if(dir<0){if(!start)return;end=start-1;unsigned int prev=line_start(end),len=end-prev;cursor=prev+(col<len?col:len);}else{end=line_end(cursor);if(end>=source_length)return;unsigned int next=end+1,next_end=line_end(next),len=next_end-next;cursor=next+(col<len?col:len);}}
static void insert_char(char c){if(source_length+1>=SRC_CAP)return;for(unsigned int i=source_length+1;i>cursor;--i)source[i]=source[i-1];source[cursor++]=c;++source_length;editor_status="UNSAVED";}
static void erase_before(void){if(!cursor)return;for(unsigned int i=cursor-1;i<source_length;++i)source[i]=source[i+1];--cursor;--source_length;editor_status="UNSAVED";}
static void draw_editor(void){kixgl_glClearColor(&gl,7,17,29);kixgl_glClear(&gl,GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);kixui_rect(gl.color,W,H,0,0,W,20,15,54,78);kixui_text(gl.color,W,H,6,7,"KIXGL DEVGAMES - KGL EDITOR",155,226,255);unsigned int current=line_number(cursor),scroll=current>15?current-15:0,p=0,line=0,row=0;while(p<source_length&&row<17){unsigned int end=line_end(p);if(line>=scroll){char shown[76];unsigned int n=end-p;if(n>72)n=72;for(unsigned int i=0;i<n;++i)shown[i]=source[p+i];shown[n]=0;kixui_number(gl.color,W,H,4,30+(int)row*9,line+1,100,160,190);kixui_text(gl.color,W,H,22,30+(int)row*9,shown,220,232,242);if(line==current){unsigned int col=cursor-p;if(col>70)col=70;kixui_rect(gl.color,W,H,22+(int)col*4,37+(int)row*9,2,1,255,205,105);}++row;}p=end<source_length?end+1:end;++line;}if(!source_length)kixui_text(gl.color,W,H,24,34,"KGL 1",220,232,242);kixui_rect(gl.color,W,H,0,211,W,29,9,26,40);kixui_text(gl.color,W,H,5,216,"CTRL S SAVE  CTRL O LOAD  CTRL R RUN",145,211,230);kixui_text(gl.color,W,H,5,229,editor_status,255,200,120);(void)gl.api->gui_blit(gl.window,gl.color,W,H);}
static void load_next(const KixProgramAPI* api){refresh_files(api);if(!file_count){editor_status="NO KGL FILE";return;}unsigned int selected=0;for(unsigned int i=0;i<file_count;++i)if(same_word(file_names[i],filename))selected=(i+1)%file_count;if(load_named(api,file_names[selected]))editor_status="FILE LOADED";else editor_status="LOAD FAILED";}
static void edit_key(const KixProgramAPI* api,int key){if(key==KIX_KEY_LEFT){if(cursor)--cursor;}else if(key==KIX_KEY_RIGHT){if(cursor<source_length)++cursor;}else if(key==KIX_KEY_UP)move_vertical(-1);else if(key==KIX_KEY_DOWN)move_vertical(1);else if(key==KIX_KEY_HOME)cursor=line_start(cursor);else if(key==KIX_KEY_END)cursor=line_end(cursor);else if(key==KIX_KEY_DELETE){if(cursor<source_length){for(unsigned int i=cursor;i<source_length;++i)source[i]=source[i+1];--source_length;editor_status="UNSAVED";}}else if(key==8||key==127)erase_before();else if(key=='\n'||key=='\r')insert_char('\n');else if(key=='\t'){insert_char(' ');insert_char(' ');}else if(key==19){if(api->file_write&&api->file_write(filename,(const unsigned char*)source,source_length)==0){editor_status="SAVED";api->puts("KIXGL_DEVGAMES_SAVE_PASS\n");}else editor_status="SAVE FAILED";}else if(key==15)load_next(api);else if(key>=32&&key<=126)insert_char((char)key);}
void _start(const KixProgramAPI* api){
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||!api->gui_poll_key||!api->sleep||!api->file_read||!api->file_write||!api->speaker_tone||!api->get_ticks)return;
 if(!kixglInit(&gl,api,"KIXGL DevGames - KGL Studio"))return;
 kixglSetPerspectiveCorrection(&gl,1);
 refresh_files(api);if(!load_named(api,"DEMO.KGL"))default_source();api->puts("KIXGL_DEVGAMES_READY\n");
 int mode=parse_script(api)?1:0,done=0;
 if(mode){api->puts("KIXGL_DEVGAMES_PASS\n");if(render_scene())api->puts("KIXGL_DEVGAMES_RENDER_PASS\n");}else draw_editor();
 while(!done){int key=api->gui_poll_key(gl.window);if(key==27)done=1;
  else if(mode){if(key=='e'||key=='E'){mode=0;draw_editor();}else if(key==KIX_KEY_LEFT)user_yaw=clampi(user_yaw-6,-720,720);else if(key==KIX_KEY_RIGHT)user_yaw=clampi(user_yaw+6,-720,720);else if(key==KIX_KEY_UP)user_pitch=clampi(user_pitch+5,-80,80);else if(key==KIX_KEY_DOWN)user_pitch=clampi(user_pitch-5,-80,80);else if(key=='w'||key=='W')user_z=clampi(user_z+8,-600,600);else if(key=='s'||key=='S')user_z=clampi(user_z-8,-600,600);else if(key=='a'||key=='A')user_x=clampi(user_x-8,-600,600);else if(key=='d'||key=='D')user_x=clampi(user_x+8,-600,600);else if(key=='+')camera_zoom=clampi(camera_zoom+10,80,360);else if(key=='-')camera_zoom=clampi(camera_zoom-10,80,360);else if(key>='1'&&key<='7'){if(kixaudio_play_effect(api,(unsigned int)(key-'0'))==0)api->puts("KIXGL_DEVGAMES_AUDIO_PASS\n");}if(key!=-1)(void)render_scene();else if(spin_x||spin_y||spin_z)(void)render_scene();else api->sleep(1);}
  else if(key==18){if(parse_script(api)){mode=1;editor_status="RUNNING";api->puts("KIXGL_DEVGAMES_PASS\n");if(render_scene())api->puts("KIXGL_DEVGAMES_RENDER_PASS\n");}else{editor_status="SCRIPT ERROR";draw_editor();}}
  else{if(key>=0){edit_key(api,key);draw_editor();}else api->sleep(1);}
 }
 kixglShutdown(&gl);(void)api->speaker_tone(0u,0u);api->puts("KIXGL_DEVGAMES_DONE\n");
}
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
