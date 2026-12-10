#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#include "kix_program.h"
#define SRC_MAX 8192u
#define CODE_MAX 16384u
#define DATA_MAX 32768u
#define FILE_MAX 65536u
#define PATCH_MAX 512u
#define USER_BASE 0x40000000u
typedef struct Patch{unsigned int at,data_at;}Patch;
static char filename[13],source[SRC_MAX];
static unsigned char code[CODE_MAX],data[DATA_MAX],file[FILE_MAX];
static Patch patches[PATCH_MAX];
static unsigned int source_len,code_len,data_len,patch_len,failed;
static unsigned int length(const char*s){unsigned int n=0;while(s&&s[n])++n;return n;}
static int eq_ci(const char*a,const char*b){unsigned int i=0;if(!a||!b)return 0;while(a[i]&&b[i]){char x=a[i],y=b[i];if(x>='a'&&x<='z')x-=32;if(y>='a'&&y<='z')y-=32;if(x!=y)return 0;++i;}return a[i]==b[i];}
static int has(unsigned int p,const char*s){unsigned int i=0;while(s[i]){if(p+i>=source_len||source[p+i]!=s[i])return 0;++i;}return 1;}
static int ident(char c){return(c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_';}
static void skip(unsigned int*p){for(;;){while(*p<source_len&&(source[*p]==' '||source[*p]=='\t'||source[*p]=='\r'||source[*p]=='\n'))++*p;if(*p+1u<source_len&&source[*p]=='/'&&source[*p+1u]=='/'){*p+=2u;while(*p<source_len&&source[*p]!='\n')++*p;continue;}if(*p+1u<source_len&&source[*p]=='/'&&source[*p+1u]=='*'){*p+=2u;while(*p+1u<source_len&&!(source[*p]=='*'&&source[*p+1u]=='/'))++*p;if(*p+1u<source_len)*p+=2u;else *p=source_len;continue;}return;}}
static void byte(unsigned int v){if(code_len<CODE_MAX)code[code_len++]=(unsigned char)v;else failed=1u;}
static void word(unsigned int v){byte(v);byte(v>>8);byte(v>>16);byte(v>>24);}
static void api_call(unsigned int offset,int has_arg,unsigned int value){byte(0x8B);byte(0x44);byte(0x24);byte(0x04);if(has_arg){byte(0x68);word(value);}byte(0xFF);byte(0x50);byte(offset);if(has_arg){byte(0x83);byte(0xC4);byte(0x04);}}
static int add_string(const char*s,unsigned int n,unsigned int*at){if(data_len+n+1u>DATA_MAX)return 0;*at=data_len;for(unsigned int i=0;i<n;++i)data[data_len++]=(unsigned char)s[i];data[data_len++]=0;return 1;}
static int string_arg(unsigned int*p,unsigned int*at){char temp[1024];unsigned int n=0;skip(p);if(*p>=source_len||source[*p]!='"')return 0;++*p;while(*p<source_len&&source[*p]!='"'){unsigned char c=(unsigned char)source[(*p)++];if(c=='\\'){if(*p>=source_len)return 0;c=(unsigned char)source[(*p)++];if(c=='n')c='\n';else if(c=='r')c='\r';else if(c=='t')c='\t';else if(c=='0')c=0;else if(c!='"'&&c!='\\')return 0;}if(n+1u>=sizeof(temp))return 0;temp[n++]=(char)c;}if(*p>=source_len||source[*p]!='"')return 0;++*p;return add_string(temp,n,at);}
static int char_arg(unsigned int*p,unsigned int*v){skip(p);if(*p>=source_len||source[*p]!='\'')return 0;++*p;if(*p>=source_len)return 0;unsigned int c=(unsigned char)source[(*p)++];if(c=='\\'){if(*p>=source_len)return 0;c=(unsigned char)source[(*p)++];if(c=='n')c='\n';else if(c=='r')c='\r';else if(c=='t')c='\t';else if(c=='0')c=0;else if(c!='\''&&c!='\\')return 0;}if(*p>=source_len||source[*p]!='\'')return 0;++*p;*v=c;return 1;}
static int number_arg(unsigned int*p,unsigned int*v){unsigned int base=10u,n=0,x=0;skip(p);if(*p+1u<source_len&&source[*p]=='0'&&(source[*p+1u]=='x'||source[*p+1u]=='X')){base=16u;*p+=2u;}while(*p<source_len){unsigned int d;char c=source[*p];if(c>='0'&&c<='9')d=c-'0';else if(base==16u&&c>='a'&&c<='f')d=c-'a'+10u;else if(base==16u&&c>='A'&&c<='F')d=c-'A'+10u;else break;if(d>=base||x>(0xFFFFFFFFu-d)/base)return 0;x=x*base+d;++*p;++n;}if(!n)return 0;while(*p<source_len&&(source[*p]=='u'||source[*p]=='U'||source[*p]=='l'||source[*p]=='L'))++*p;*v=x;return 1;}
static int expect(unsigned int*p,char c){skip(p);if(*p>=source_len||source[*p]!=c)return 0;++*p;return 1;}
static int valid_name(const char*s){unsigned int n=length(s),dot=13u;if(!n||n>12u||s[0]=='.'||s[n-1u]=='.')return 0;for(unsigned int i=0;i<n;++i){char c=s[i];if(c=='.'){if(dot!=13u)return 0;dot=i;continue;}if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return 0;}unsigned int base=dot==13u?n:dot,ext=dot==13u?0u:n-dot-1u;return base&&base<=8u&&ext<=3u;}
static int make_output_name(const char*in,char*out){if(eq_ci(in,"MAIN.CPP")){const char s[]="MAIN.KX";for(unsigned int i=0;i<sizeof(s);++i)out[i]=s[i];return 1;}if(eq_ci(in,"MAIN.C")){const char s[]="MAINC.KX";for(unsigned int i=0;i<sizeof(s);++i)out[i]=s[i];return 1;}unsigned int n=length(in),dot=n;for(unsigned int i=0;i<n;++i)if(in[i]=='.')dot=i;if(!dot||dot>8u)return 0;for(unsigned int i=0;i<dot;++i)out[i]=in[i];out[dot]='.';out[dot+1u]='K';out[dot+2u]='X';out[dot+3u]=0;return 1;}
static int compile(void){
 unsigned int start=source_len;for(unsigned int i=0;i+6u<=source_len;++i)if(has(i,"_start")&&(i==0u||!ident(source[i-1u]))&&(i+6u==source_len||!ident(source[i+6u]))){start=i;break;}if(start==source_len)return 0;
 unsigned int p=start+6u;while(p<source_len&&source[p]!='{')++p;if(p>=source_len)return 0;++p;code_len=data_len=patch_len=failed=0;
 while(p<source_len){
  skip(&p);if(p>=source_len||source[p]=='}')break;
  if(has(p,"return")&&(p+6u==source_len||!ident(source[p+6u]))){p+=6u;if(!expect(&p,';'))return 0;break;}
  int print=0;
  if(has(p,"api->puts")){p+=9u;print=1;}else if(has(p,"kix::print")){p+=10u;print=1;}else if(has(p,"puts")&&(p+4u==source_len||!ident(source[p+4u]))){p+=4u;print=1;}
  if(print){if(!expect(&p,'('))return 0;unsigned int at=0;if(!string_arg(&p,&at)||!expect(&p,')')||!expect(&p,';')||patch_len>=PATCH_MAX)return 0;byte(0x8B);byte(0x44);byte(0x24);byte(0x04);byte(0x68);patches[patch_len].at=code_len;patches[patch_len].data_at=at;++patch_len;word(0);byte(0xFF);byte(0x50);byte(0x04);byte(0x83);byte(0xC4);byte(0x04);continue;}
  if(has(p,"api->putc")){p+=9u;if(!expect(&p,'('))return 0;unsigned int v=0;if(!char_arg(&p,&v)||!expect(&p,')')||!expect(&p,';'))return 0;api_call(0u,1,v);continue;}
  if(has(p,"api->sleep")){p+=10u;if(!expect(&p,'('))return 0;unsigned int v=0;if(!number_arg(&p,&v)||!expect(&p,')')||!expect(&p,';'))return 0;api_call(20u,1,v);continue;}
  if(has(p,"api->yield")){p+=10u;if(!expect(&p,'(')||!expect(&p,')')||!expect(&p,';'))return 0;api_call(16u,0,0u);continue;}
  return 0;
 }
 if(failed||!code_len)return 0;byte(0xC3);if(failed||code_len+data_len>FILE_MAX-24u)return 0;
 for(unsigned int i=0;i<patch_len;++i){unsigned int v=USER_BASE+code_len+patches[i].data_at,a=patches[i].at;code[a]=(unsigned char)v;code[a+1u]=(unsigned char)(v>>8);code[a+2u]=(unsigned char)(v>>16);code[a+3u]=(unsigned char)(v>>24);}
 return 1;
}
static void put32(unsigned char*p,unsigned int v){p[0]=(unsigned char)v;p[1]=(unsigned char)(v>>8);p[2]=(unsigned char)(v>>16);p[3]=(unsigned char)(v>>24);}
void _start(const KixProgramAPI*api){
 if(!api||!api->file_read||!api->file_write||!api->program_spawn||!api->puts)return;
 unsigned int n=0;if(api->file_read("CCINPUT.TXT",(unsigned char*)filename,12u,&n)!=0||!n||n>12u){api->puts("KIXCC: no source selected. Use C++ Studio or cc/c++.\nKIXCC_COMPILE_FAIL\n");return;}
 filename[n]=0;if(!valid_name(filename)){api->puts("KIXCC: invalid FAT32 8.3 source name.\nKIXCC_COMPILE_FAIL\n");return;}
 unsigned int dot=0;while(filename[dot]&&filename[dot]!='.')++dot;if(!filename[dot]||!(eq_ci(filename+dot,".C")||eq_ci(filename+dot,".CPP"))){api->puts("KIXCC: expected .C or .CPP source.\nKIXCC_COMPILE_FAIL\n");return;}
 if(api->file_read(filename,(unsigned char*)source,SRC_MAX-1u,&source_len)!=0||!source_len||source_len>=SRC_MAX){api->puts("KIXCC: cannot read source or file exceeds 8191 bytes.\nKIXCC_COMPILE_FAIL\n");return;}
 source[source_len]=0;if(!compile()){api->puts("KIXCC: unsupported syntax. Use API print/putc/sleep/yield statements inside _start.\nKIXCC_COMPILE_FAIL\n");return;}
 char out[13]={0};if(!make_output_name(filename,out)){api->puts("KIXCC: source base name too long.\nKIXCC_COMPILE_FAIL\n");return;}
 unsigned int payload=code_len+data_len;for(unsigned int i=0;i<24u;++i)file[i]=0;
 file[0]='K';file[1]='X';file[2]='3';file[3]='2';put32(file+4u,1u);put32(file+8u,payload);put32(file+12u,payload);put32(file+16u,0u);put32(file+20u,1u);
 for(unsigned int i=0;i<code_len;++i)file[24u+i]=code[i];for(unsigned int i=0;i<data_len;++i)file[24u+code_len+i]=data[i];
 if(api->file_write(out,file,payload+24u)!=0){api->puts("KIXCC: output file write failed.\nKIXCC_COMPILE_FAIL\n");return;}
 api->puts("KIXCC_COMPILE_PASS\n");if(api->program_spawn(out))api->puts("KIXCC_RUN_PASS\n");else api->puts("KIXCC_RUN_FAIL\n");
}
