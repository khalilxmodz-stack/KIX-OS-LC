#include "kix_program.h"
#include "kix_ui.h"
#define W 320u
#define H 240u
typedef struct Parser{const char* p;int error;}Parser;
#define KIX_INT_MAX 2147483647
#define KIX_INT_MIN (-2147483647-1)
static unsigned char* frame;
static char expression[48];
static char output[32];
static unsigned int length=0;
static int dirty=1;
static int expr(Parser* p);
static void spaces(Parser* p){while(*p->p==' ')++p->p;}
static int factor(Parser* p){
 spaces(p);int sign=1;if(*p->p=='+'||*p->p=='-'){if(*p->p++=='-')sign=-1;spaces(p);}
 if(*p->p=='('){++p->p;int v=expr(p);spaces(p);if(*p->p!=')')p->error=1;else ++p->p;return sign*v;}
 if(*p->p<'0'||*p->p>'9'){p->error=1;return 0;}
 int v=0;while(*p->p>='0'&&*p->p<='9'){int digit=*p->p++-'0';if(v>(KIX_INT_MAX-digit)/10){p->error=1;return 0;}v=v*10+digit;}
 return sign<0?-v:v;
}
static int multiply_checked(int a,int b,int* error){
 if(!a||!b)return 0;
 if(a>0){if(b>0&&a>KIX_INT_MAX/b){*error=1;return 0;}if(b<0&&b<KIX_INT_MIN/a){*error=1;return 0;}}
 else{if(b>0&&a<KIX_INT_MIN/b){*error=1;return 0;}if(b<0&&a<KIX_INT_MAX/b){*error=1;return 0;}}
 return a*b;
}
static int term(Parser* p){
 int v=factor(p);for(;;){spaces(p);char op=*p->p;if(op!='*'&&op!='/'&&op!='%')break;++p->p;int rhs=factor(p);
  if(op=='*')v=multiply_checked(v,rhs,&p->error);
  else if(!rhs)p->error=1;
  else if(v==KIX_INT_MIN&&rhs==-1){if(op=='/')p->error=1;else v=0;}
  else if(op=='/')v/=rhs;else v%=rhs;
 }return v;
}
static int expr(Parser* p){
 int v=term(p);for(;;){spaces(p);char op=*p->p;if(op!='+'&&op!='-')break;++p->p;int rhs=term(p);
  if(op=='+'){if((rhs>0&&v>KIX_INT_MAX-rhs)||(rhs<0&&v<KIX_INT_MIN-rhs))p->error=1;else v+=rhs;}
  else{if((rhs<0&&v>KIX_INT_MAX+rhs)||(rhs>0&&v<KIX_INT_MIN+rhs))p->error=1;else v-=rhs;}
 }return v;
}
static void set_result(void){
 Parser p={expression,0};int value=expr(&p);spaces(&p);
 if(!expression[0]||p.error||*p.p){const char* e="ERROR";unsigned int i=0;while(e[i]&&i<sizeof(output)-1u){output[i]=e[i];++i;}output[i]=0;}
 else{
  char rev[16];unsigned int n=0;unsigned int v;
  if(value<0){output[0]='-';v=(unsigned int)(-(value+1))+1u;}else{output[0]=0;v=(unsigned int)value;}
  do{rev[n++]=(char)('0'+v%10u);v/=10u;}while(v&&n<sizeof(rev));
  unsigned int at=value<0?1u:0u;while(n)output[at++]=rev[--n];output[at]=0;
 }
 dirty=1;
}
static void append(char c){if(length+1u<sizeof(expression)){expression[length++]=c;expression[length]=0;dirty=1;}}
static void backspace(void){if(length){expression[--length]=0;dirty=1;}}
static void clear(void){length=0;expression[0]=0;output[0]=0;dirty=1;}
static void input_key(int key){
 if(key==27)return;
 if(key=='\n'||key=='='){set_result();return;}
 if(key=='\b'||key==KIX_KEY_DELETE){backspace();return;}
 if(key=='c'||key=='C'){clear();return;}
 if((key>='0'&&key<='9')||key=='+'||key=='-'||key=='*'||key=='/'||key=='%'||key=='('||key==')'||key=='.')append((char)key);
}
static void render(void){
 kixui_rect(frame,W,H,0,0,W,H,7,17,29);
 kixui_rect(frame,W,H,0,0,W,19,15,54,78);
 kixui_text(frame,W,H,7,7,"KIX CALCULATOR RING 3",155,226,255);
 kixui_rect(frame,W,H,12,32,296,48,17,39,59);
 kixui_text(frame,W,H,19,39,"EXPRESSION",126,193,222);
 kixui_text(frame,W,H,19,58,expression[0]?expression:"0",242,249,255);
 kixui_text(frame,W,H,17,88,"RESULT",123,222,167);
 kixui_text(frame,W,H,65,88,output,155,239,183);
 static const char* keys[20]={"7","8","9","/","4","5","6","*","1","2","3","-","0",".","=","+","C","(",")","%"};
 for(unsigned int row=0;row<5u;++row)for(unsigned int col=0;col<4u;++col){
  unsigned int i=row*4u+col;int x=17+(int)col*73,y=111+(int)row*23;
  kixui_rect(frame,W,H,x,y,67,19,24,55,78);
  kixui_rect(frame,W,H,x,y,67,1,52,117,151);
  kixui_text(frame,W,H,x+30,y+7,keys[i],i==14?145:231,i==14?244:243,i==14?181:250);
 }
 kixui_text(frame,W,H,8,231,"ENTER EQUALS   BACKSPACE DELETE   ESC CLOSE",135,177,205);
 (void)frame;
}
static void click(unsigned int x,unsigned int y){
 if(x<17u||x>=309u||y<111u||y>=226u)return;
 unsigned int col=(x-17u)/73u,row=(y-111u)/23u;
 if(col>=4u||row>=5u)return;
 static const char keys[20]={'7','8','9','/','4','5','6','*','1','2','3','-','0','.','=','+','c','(',')','%'};
 input_key(keys[row*4u+col]);
}
void _start(const KixProgramAPI* api){
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||!api->gui_poll_key||!api->gui_poll_mouse||!api->sleep)return;
 frame=(unsigned char*)api->alloc(W*H*3u);if(!frame)return;
 unsigned int win=api->gui_open("KIX Calculator - Ring 3");if(!win){api->free(frame);return;}
 clear();api->puts("KIXCALC_RING3_READY\n");unsigned int previous=0,x=0,y=0,b=0;int done=0,first=1;
 while(!done){
  int key;while((key=api->gui_poll_key(win))!=-1){if(key==27){done=1;break;}input_key(key);}
  if(done)break;
  if(api->gui_poll_mouse(win,&x,&y,&b)==0&&(b&1u)&&!(previous&1u))click(x,y);
  previous=b;
  if(dirty||first){render();if(api->gui_blit(win,frame,W,H)!=0)break;dirty=0;first=0;api->puts("KIXCALC_FRAME_PASS\n");}
  api->sleep(1u);
 }
 (void)api->gui_close(win);api->puts("KIXCALC_DONE\n");api->free(frame);
}
