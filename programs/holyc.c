#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#include "kix_program.h"
#define SRC_MAX 8192u
#define CODE_MAX 16384u
#define DATA_MAX 32768u
#define FILE_MAX 65536u
#define USER_BASE 0x40000000u
typedef struct PrintPatch { unsigned int immediate_offset,data_offset; } PrintPatch;
static char filename[13],source[SRC_MAX];
static unsigned char code[CODE_MAX],data[DATA_MAX],output[FILE_MAX];
static PrintPatch patches[128];
static unsigned int source_len,cursor,code_len,data_len,patch_count,failed;
static unsigned int str_len(const char*s){unsigned int n=0;while(s&&s[n])++n;return n;}
static char up(char c){return c>='a'&&c<='z'?(char)(c-32):c;}
static int equal_ci(const char*a,const char*b){while(*a&&*b&&up(*a)==up(*b)){++a;++b;}return !*a&&!*b;}
static int valid_name(const char*s){
 unsigned int n=str_len(s),dot=13u;if(!n||n>12u||s[0]=='.'||s[n-1u]=='.')return 0;
 for(unsigned int i=0;i<n;++i){char c=s[i];if(c=='.'){if(dot!=13u)return 0;dot=i;continue;}
  if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return 0;}
 return dot!=13u&&dot>0u&&dot<=8u&&n-dot-1u==2u&&up(s[dot+1u])=='H'&&up(s[dot+2u])=='C';
}
static void skip_space(void){
 for(;;){
  while(cursor<source_len&&(source[cursor]==' '||source[cursor]=='\t'||source[cursor]=='\r'||source[cursor]=='\n'))++cursor;
  if(cursor+1u<source_len&&source[cursor]=='/'&&source[cursor+1u]=='/'){cursor+=2u;while(cursor<source_len&&source[cursor]!='\n')++cursor;continue;}
  if(cursor+1u<source_len&&source[cursor]=='/'&&source[cursor+1u]=='*'){
   cursor+=2u;while(cursor+1u<source_len&&!(source[cursor]=='*'&&source[cursor+1u]=='/'))++cursor;
   if(cursor+1u>=source_len){failed=1u;cursor=source_len;return;}cursor+=2u;continue;
  }
  return;
 }
}
static int word_char(char c){return(c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_';}
static int consume_word(const char*w){
 unsigned int n=str_len(w);skip_space();if(cursor+n>source_len)return 0;
 for(unsigned int i=0;i<n;++i)if(up(source[cursor+i])!=up(w[i]))return 0;
 if(cursor+n<source_len&&word_char(source[cursor+n]))return 0;cursor+=n;return 1;
}
static int expect_char(char c){skip_space();if(cursor>=source_len||source[cursor]!=c){failed=1u;return 0;}++cursor;return 1;}
static int identifier(char*out,unsigned int cap){
 skip_space();if(cursor>=source_len||!((source[cursor]>='A'&&source[cursor]<='Z')||(source[cursor]>='a'&&source[cursor]<='z')||source[cursor]=='_'))return 0;
 unsigned int n=0;while(cursor<source_len&&word_char(source[cursor])){if(n+1u>=cap){failed=1u;return 0;}out[n++]=source[cursor++];}out[n]=0;return 1;
}
static int string_literal(char*out,unsigned int cap){
 skip_space();if(cursor>=source_len||source[cursor]!='"')return 0;++cursor;unsigned int n=0;
 while(cursor<source_len&&source[cursor]!='"'){
  unsigned char c=(unsigned char)source[cursor++];
  if(c=='\\'){if(cursor>=source_len)return 0;c=(unsigned char)source[cursor++];
   if(c=='n')c='\n';else if(c=='r')c='\r';else if(c=='t')c='\t';else if(c=='0')c=0;
   else if(c!='"'&&c!='\\')return 0;}
  if(n+1u>=cap){failed=1u;return 0;}out[n++]=(char)c;
 }
 if(cursor>=source_len)return 0;++cursor;out[n]=0;return 1;
}
static int char_or_number(unsigned int*out){
 skip_space();
 if(cursor<source_len&&source[cursor]=='\''){
  ++cursor;if(cursor>=source_len)return 0;unsigned int c=(unsigned char)source[cursor++];
  if(c=='\\'){if(cursor>=source_len)return 0;c=(unsigned char)source[cursor++];
   if(c=='n')c='\n';else if(c=='r')c='\r';else if(c=='t')c='\t';else if(c=='0')c=0;else if(c!='\''&&c!='\\')return 0;}
  if(cursor>=source_len||source[cursor++]!='\'')return 0;*out=c;return 1;
 }
 unsigned int base=10u,n=0,x=0;
 if(cursor+1u<source_len&&source[cursor]=='0'&&(source[cursor+1u]=='x'||source[cursor+1u]=='X')){base=16u;cursor+=2u;}
 while(cursor<source_len){char c=source[cursor];unsigned int d;
  if(c>='0'&&c<='9')d=(unsigned int)(c-'0');else if(base==16u&&c>='a'&&c<='f')d=(unsigned int)(c-'a'+10);
  else if(base==16u&&c>='A'&&c<='F')d=(unsigned int)(c-'A'+10);else break;
  if(d>=base||x>(0xFFFFFFFFu-d)/base)return 0;x=x*base+d;++cursor;++n;
 }
 if(!n)return 0;*out=x;return 1;
}
static void byte(unsigned int v){if(code_len>=CODE_MAX){failed=1u;return;}code[code_len++]=(unsigned char)v;}
static void dword(unsigned int v){byte(v);byte(v>>8);byte(v>>16);byte(v>>24);}
static int add_string(const char*s,unsigned int n,unsigned int*offset){
 if(data_len+n+1u>DATA_MAX){failed=1u;return 0;}*offset=data_len;
 for(unsigned int i=0;i<n;++i)data[data_len++]=(unsigned char)s[i];data[data_len++]=0;return 1;
}
static void api_call(unsigned int offset,int has_arg,unsigned int value){
 byte(0x8B);byte(0x44);byte(0x24);byte(0x04);
 if(has_arg){byte(0x68);dword(value);}
 byte(0xFF);byte(0x50);byte(offset);
 if(has_arg){byte(0x83);byte(0xC4);byte(0x04);}
}
static int emit_print(const char*s){
 unsigned int n=str_len(s),data_at=0;if(patch_count>=128u||!add_string(s,n,&data_at))return 0;
 byte(0x8B);byte(0x44);byte(0x24);byte(0x04);byte(0x68);
 patches[patch_count].immediate_offset=code_len;patches[patch_count].data_offset=data_at;++patch_count;dword(0);
 byte(0xFF);byte(0x50);byte(0x04);byte(0x83);byte(0xC4);byte(0x04);return !failed;
}
static int statement(void){
 char text[1024];unsigned int value=0;skip_space();if(cursor>=source_len)return 0;
 if(source[cursor]=='"'){if(!string_literal(text,sizeof(text))||!expect_char(';'))return 0;return emit_print(text);}
 if(consume_word("Print")||consume_word("PutS")||consume_word("puts")){
  if(!expect_char('(')||!string_literal(text,sizeof(text))||!expect_char(')')||!expect_char(';'))return 0;return emit_print(text);}
 if(consume_word("PutChar")||consume_word("putc")){
  if(!expect_char('(')||!char_or_number(&value)||!expect_char(')')||!expect_char(';'))return 0;api_call(0u,1,value);return !failed;}
 if(consume_word("Sleep")){
  if(!expect_char('(')||!char_or_number(&value)||!expect_char(')')||!expect_char(';'))return 0;api_call(20u,1,value);return !failed;}
 if(consume_word("Yield")){if(!expect_char('(')||!expect_char(')')||!expect_char(';'))return 0;api_call(16u,0,0);return !failed;}
 if(consume_word("return")){if(!expect_char(';'))return 0;return 2;}
 failed=1u;return 0;
}
static int compile_source(void){
 char type[16],name[32];cursor=code_len=data_len=patch_count=failed=0;skip_space();
 if(!identifier(type,sizeof(type))||!(equal_ci(type,"U0")||equal_ci(type,"I64")||equal_ci(type,"I32")||equal_ci(type,"U32")))return 0;
 if(!identifier(name,sizeof(name))||!equal_ci(name,"Main")||!expect_char('(')||!expect_char(')')||!expect_char('{'))return 0;
 for(;;){skip_space();if(cursor>=source_len){failed=1u;return 0;}if(source[cursor]=='}'){++cursor;break;}
  int result=statement();if(!result)return 0;if(result==2){skip_space();if(cursor>=source_len||source[cursor]!='}'){failed=1u;return 0;}++cursor;break;}}
 skip_space();if(cursor<source_len){if(!consume_word("Main")||!expect_char(';'))return 0;}
 skip_space();if(cursor!=source_len||failed||!code_len)return 0;byte(0xC3);
 if(failed||code_len+data_len+24u>FILE_MAX)return 0;
 for(unsigned int i=0;i<patch_count;++i){unsigned int address=USER_BASE+code_len+patches[i].data_offset,at=patches[i].immediate_offset;
  code[at]=(unsigned char)address;code[at+1u]=(unsigned char)(address>>8);code[at+2u]=(unsigned char)(address>>16);code[at+3u]=(unsigned char)(address>>24);}
 return 1;
}
static void put32(unsigned char*p,unsigned int v){p[0]=(unsigned char)v;p[1]=(unsigned char)(v>>8);p[2]=(unsigned char)(v>>16);p[3]=(unsigned char)(v>>24);}
static void error(const KixProgramAPI*api,const char*text){if(api&&api->puts)api->puts(text);}
void _start(const KixProgramAPI*api){
 if(!api||!api->file_read||!api->file_write||!api->program_spawn||!api->puts)return;
 unsigned int n=0;
 if(api->file_read("HCPATH.TXT",(unsigned char*)filename,sizeof(filename)-1u,&n)!=0||!n||n>=sizeof(filename)){
  error(api,"HolyC: no .HC source selected. Use Nano Run or holyc FILE.HC.\nHOLYC_COMPILE_FAIL\n");return;}
 filename[n]=0;if(!valid_name(filename)){error(api,"HolyC: use a FAT32 8.3 .HC filename.\nHOLYC_COMPILE_FAIL\n");return;}
 source_len=0;
 if(api->file_read(filename,(unsigned char*)source,SRC_MAX-1u,&source_len)!=0||!source_len||source_len>=SRC_MAX){
  error(api,"HolyC: source is empty, unreadable, or larger than 8191 bytes.\nHOLYC_COMPILE_FAIL\n");return;}
 source[source_len]=0;if(!compile_source()){
  error(api,"HolyC: unsupported syntax. See README for the supported KIX HolyC subset.\nHOLYC_COMPILE_FAIL\n");return;}
 unsigned int base=0;while(filename[base]&&filename[base]!='.')++base;
 if(!base||base>8u){error(api,"HolyC: invalid output basename.\nHOLYC_COMPILE_FAIL\n");return;}
 char out_name[13]={0};for(unsigned int i=0;i<base;++i)out_name[i]=filename[i];
 out_name[base]='.';out_name[base+1u]='K';out_name[base+2u]='X';
 unsigned int payload=code_len+data_len;for(unsigned int i=0;i<24u;++i)output[i]=0;
 output[0]='K';output[1]='X';output[2]='3';output[3]='2';put32(output+4u,1u);
 put32(output+8u,payload);put32(output+12u,payload);put32(output+16u,0);put32(output+20u,1);
 for(unsigned int i=0;i<code_len;++i)output[24u+i]=code[i];
 for(unsigned int i=0;i<data_len;++i)output[24u+code_len+i]=data[i];
 if(api->file_write(out_name,output,payload+24u)!=0){error(api,"HolyC: KX32 output write failed.\nHOLYC_COMPILE_FAIL\n");return;}
 api->puts("HOLYC_COMPILE_PASS\n");
 if(api->program_spawn(out_name))api->puts("HOLYC_RUN_PASS\n");else api->puts("HOLYC_RUN_FAIL\n");
}
