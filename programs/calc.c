#include "kix_program.h"
#include "kix_ui.h"
#define W 320u
#define H 240u
typedef struct Parser{const char* p;int error;}Parser;
static unsigned char* frame;
static char expression[48];
static char output[32];
static unsigned int length=0;
static int dirty=1;
static long long expr(Parser* p);
static void spaces(Parser* p){while(*p->p==' ')++p->p;}
static long long factor(Parser* p){
 spaces(p);int sign=1;if(*p->p=='+'||*p->p=='-'){if(*p->p++=='-')sign=-1;spaces(p);}
 if(*p->p=='('){++p->p;long long v=expr(p);spaces(p);if(*p->p!=')')p->error=1;else ++p->p;return sign*v;}
 if(*p->p<'0'||*p->p>'9'){p->error=1;return 0;}
 long long v=0;while(*p->p>='0'&&*p->p<='9'){v=v*10+(*p->p++-'0');if(v>2147483648LL){p->error=1;return 0;}}
 return sign*v;
}
static long long term(Parser* p){
 long long v=factor(p);for(;;){spaces(p);char op=*p->p;if(op!='*'&&op!='/'&&op!='%')break;++p->p;
  long long rhs=factor(p);if(op=='*')v*=rhs;else if(!rhs)p->error=1;else if(op=='/')v/=rhs;else v%=rhs;
  if(v>2147483647LL||v<(-2147483647LL-1LL))p->error=1;
 }return v;
}
static long long expr(Parser* p){
 long long v=term(p);for(;;){spaces(p);char op=*p->p;if(op!='+'&&op!='-')break;++p->p;
  long long rhs=term(p);if(op=='+')v+=rhs;else v-=rhs;
  if(v>2147483647LL||v<(-2147483647LL-1LL))p->error=1;
 }return v;
}
static void set_result(void){
 Parser p={expression,0};long long value=expr(&p);spaces(&p);
 if(!expression[0]||p.error||*p.p){const char* e="ERROR";unsigned int i=0;while(e[i]&&i<sizeof(output)-1u){output[i]=e[i];++i;}output[i]=0;}
 else{
  char rev[16];unsigned int n=0;unsigned long long v;
  if(value<0){output[0]='-';v=(unsigned long long)(-value);}else{output[0]=0;v=(unsigned long long)value;}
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
