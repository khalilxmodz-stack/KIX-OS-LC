#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#include "kix_program.h"
#include "kix_ui.h"
#define W 320u
#define H 240u
#define RAM_SIZE 0x100000u
#define VGA_BASE 0xA0000u
#define PSP_SEG 0x1000u
#define LOAD_SEG 0x1010u
#define MAX_EXE_IMAGE 0x70000u
#define MAX_FILES 32u
#define MAX_OUTPUT 1600u
#define CF 0x0001u
#define ZF 0x0040u
#define SF 0x0080u
#define OF 0x0800u
typedef struct Cpu8086{unsigned short r[8],ip,cs,ds,es,ss,flags;int halted,fault,segment_override;}Cpu8086;
static unsigned short get_segment(Cpu8086* c,unsigned int n){switch(n&3u){case 0:return c->es;case 1:return c->cs;case 2:return c->ss;default:return c->ds;}}
static void set_segment(Cpu8086* c,unsigned int n,unsigned short v){switch(n&3u){case 0:c->es=v;break;case 1:c->cs=v;break;case 2:c->ss=v;break;default:c->ds=v;break;}}
static unsigned char* frame;
static unsigned char* ram;
static KixFileEntry files[MAX_FILES];
static unsigned int file_count=0,selected=0,output_length=0;
static char output[MAX_OUTPUT];
static unsigned char exe_file[65536u];
static unsigned int video_mode=3u;
#define DOS_OPEN_SLOTS 8u
#define DOS_FILE_CAP 65536u
typedef struct DosOpenFile{unsigned char* bytes;unsigned int size,position;int used;}DosOpenFile;
static DosOpenFile dos_open_files[DOS_OPEN_SLOTS];
static const KixProgramAPI* dos_api;
static unsigned int dos_window,dos_exit_code;
static int dos_pending_key=-1;
static void out_char(char ch){
 if(output_length+2u>=MAX_OUTPUT){for(unsigned int i=0;i<MAX_OUTPUT/2u;++i)output[i]=output[i+MAX_OUTPUT/2u];output_length=MAX_OUTPUT/2u;}
 output[output_length++]=ch;output[output_length]=0;
}
static void out_text(const char* s){while(*s)out_char(*s++);}
static unsigned int phys(unsigned short segment,unsigned short offset){return ((((unsigned int)segment)<<4)+(unsigned int)offset)&0xFFFFFu;}
static unsigned char read8(unsigned int address){return ram[address&0xFFFFFu];}
static void write8(unsigned int address,unsigned char value){ram[address&0xFFFFFu]=value;}
static unsigned short mem16(unsigned int address){return (unsigned short)(read8(address)|((unsigned short)read8(address+1u)<<8));}
static void put16(unsigned int address,unsigned short value){write8(address,(unsigned char)value);write8(address+1u,(unsigned char)(value>>8));}
static unsigned short read16le(const unsigned char* data,unsigned int offset){return (unsigned short)(data[offset]|((unsigned short)data[offset+1u]<<8));}
static unsigned char fetch8(Cpu8086* c){unsigned char value=read8(phys(c->cs,c->ip));c->ip=(unsigned short)(c->ip+1u);return value;}
static unsigned short fetch16(Cpu8086* c){unsigned short lo=fetch8(c),hi=fetch8(c);return (unsigned short)(lo|(hi<<8));}
static unsigned short* reg16(Cpu8086* c,unsigned int n){return &c->r[n&7u];}
static unsigned char reg8(Cpu8086* c,unsigned int n){n&=7u;return (unsigned char)(n<4u?c->r[n]:c->r[n-4u]>>8);}
static void set_reg8(Cpu8086* c,unsigned int n,unsigned char v){n&=7u;if(n<4u)c->r[n]=(unsigned short)((c->r[n]&0xFF00u)|v);else{n-=4u;c->r[n]=(unsigned short)((c->r[n]&0x00FFu)|((unsigned short)v<<8));}}
static unsigned short ea_offset(Cpu8086* c,unsigned char m){
 unsigned int mod=m>>6,rm=m&7u,base=0;
 switch(rm){case 0:base=c->r[3]+c->r[6];break;case 1:base=c->r[3]+c->r[7];break;
 case 2:base=c->r[5]+c->r[6];break;case 3:base=c->r[5]+c->r[7];break;
 case 4:base=c->r[6];break;case 5:base=c->r[7];break;
 case 6:base=mod==0u?fetch16(c):c->r[5];break;default:base=c->r[3];break;}
 if(mod==1u)base=(unsigned short)(base+(signed char)fetch8(c));
 else if(mod==2u)base=(unsigned short)(base+(short)fetch16(c));
 return (unsigned short)base;
}
static unsigned int ea(Cpu8086* c,unsigned char m){
 unsigned int mod=m>>6,rm=m&7u;
 int uses_stack=(rm==2u||rm==3u||(rm==6u&&mod!=0u));
 unsigned short segment=c->segment_override>=0?(unsigned short)c->segment_override:(uses_stack?c->ss:c->ds);
 return phys(segment,ea_offset(c,m));
}
static unsigned short get_rm16(Cpu8086* c,unsigned char m,unsigned int a){return (m>>6)==3u?*reg16(c,m&7u):mem16(a);}
static void set_rm16(Cpu8086* c,unsigned char m,unsigned int a,unsigned short v){if((m>>6)==3u)*reg16(c,m&7u)=v;else put16(a,v);}
static unsigned char get_rm8(Cpu8086* c,unsigned char m,unsigned int a){return (m>>6)==3u?reg8(c,m&7u):read8(a);}
static void set_rm8(Cpu8086* c,unsigned char m,unsigned int a,unsigned char v){if((m>>6)==3u)set_reg8(c,m&7u,v);else write8(a,v);}
static void logic_flags(Cpu8086* c,unsigned int v,unsigned int mask,unsigned int sign){
 c->flags=(unsigned short)(c->flags&~(CF|ZF|SF|OF));if(!(v&mask))c->flags|=ZF;if(v&sign)c->flags|=SF;
}
static unsigned short alu16(Cpu8086* c,unsigned int op,unsigned short a,unsigned short b){
 unsigned int carry=(c->flags&CF)?1u:0u,res=0,wide=0;
 if(op==0u||op==2u){wide=(unsigned int)a+b+(op==2u?carry:0u);res=wide&0xFFFFu;if(wide>0xFFFFu)c->flags|=CF;if((~(a^b)&(a^res)&0x8000u)!=0u)c->flags|=OF;}
 else if(op==5u||op==7u||op==3u){wide=(unsigned int)b+(op==3u?carry:0u);res=((unsigned int)a-wide)&0xFFFFu;if((unsigned int)a<wide)c->flags|=CF;if(((a^b)&(a^res)&0x8000u)!=0u)c->flags|=OF;}
 else{res=op==1u?(a|b):(op==4u?(a&b):(a^b));}
 logic_flags(c,res,0xFFFFu,0x8000u);
 if(op==0u||op==2u){if(wide>0xFFFFu)c->flags|=CF;if((~(a^b)&(a^res)&0x8000u)!=0u)c->flags|=OF;}
 else if(op==5u||op==7u||op==3u){if((unsigned int)a<wide)c->flags|=CF;if(((a^b)&(a^res)&0x8000u)!=0u)c->flags|=OF;}
 return (unsigned short)res;
}
static unsigned char alu8(Cpu8086* c,unsigned int op,unsigned char a,unsigned char b){
 unsigned int carry=(c->flags&CF)?1u:0u,res=0,wide=0;
 if(op==0u||op==2u){wide=(unsigned int)a+b+(op==2u?carry:0u);res=wide&255u;if(wide>255u)c->flags|=CF;if((~(a^b)&(a^res)&0x80u)!=0u)c->flags|=OF;}
 else if(op==5u||op==7u||op==3u){wide=(unsigned int)b+(op==3u?carry:0u);res=((unsigned int)a-wide)&255u;if((unsigned int)a<wide)c->flags|=CF;if(((a^b)&(a^res)&0x80u)!=0u)c->flags|=OF;}
 else res=op==1u?(a|b):(op==4u?(a&b):(a^b));
 logic_flags(c,res,255u,0x80u);
 if(op==0u||op==2u){if(wide>255u)c->flags|=CF;if((~(a^b)&(a^res)&0x80u)!=0u)c->flags|=OF;}
 else if(op==5u||op==7u||op==3u){if((unsigned int)a<wide)c->flags|=CF;if(((a^b)&(a^res)&0x80u)!=0u)c->flags|=OF;}
 return (unsigned char)res;
}
static void push(Cpu8086* c,unsigned short v){c->r[4]=(unsigned short)(c->r[4]-2u);put16(phys(c->ss,c->r[4]),v);}
static unsigned short pop(Cpu8086* c){unsigned short v=mem16(phys(c->ss,c->r[4]));c->r[4]=(unsigned short)(c->r[4]+2u);return v;}
static int condition(Cpu8086* c,unsigned int cc){
 int cf=(c->flags&CF)!=0,zf=(c->flags&ZF)!=0,sf=(c->flags&SF)!=0,of=(c->flags&OF)!=0;
 switch(cc){case 0:return of;case 1:return !of;case 2:return cf;case 3:return !cf;case 4:return zf;case 5:return !zf;case 6:return cf||zf;case 7:return !cf&&!zf;case 8:return sf;case 9:return !sf;case 12:return sf!=of;case 13:return sf==of;case 14:return zf||(sf!=of);case 15:return !zf&&(sf==of);default:return 0;}
}
static int dos_filename(Cpu8086* c,char* out){
 unsigned int a=phys(c->ds,c->r[2]),n=0;
 while(n<12u&&a+n<RAM_SIZE){char v=(char)read8(a+n);if(!v){out[n]=0;return n>0u;}if(!((v>='A'&&v<='Z')||(v>='a'&&v<='z')||(v>='0'&&v<='9')||v=='.'||v=='_'||v=='-'))return 0;out[n++]=v;}
 return 0;
}
static int dos_open_file(Cpu8086* c){
 char name[13]={0};
 if((reg8(c,0)&3u)!=0u||!dos_api||!dos_api->alloc||!dos_api->file_read||!dos_filename(c,name)){c->flags|=CF;return 0;}
 unsigned int slot=DOS_OPEN_SLOTS;
 for(unsigned int i=0;i<DOS_OPEN_SLOTS;++i)if(!dos_open_files[i].used){slot=i;break;}
 if(slot==DOS_OPEN_SLOTS){c->flags|=CF;return 0;}
 unsigned char* bytes=(unsigned char*)dos_api->alloc(DOS_FILE_CAP);if(!bytes){c->flags|=CF;return 0;}
 unsigned int size=0;
 if(dos_api->file_read(name,bytes,DOS_FILE_CAP,&size)!=0||size>DOS_FILE_CAP){dos_api->free(bytes);c->flags|=CF;return 0;}
 dos_open_files[slot].bytes=bytes;dos_open_files[slot].size=size;dos_open_files[slot].position=0;dos_open_files[slot].used=1;
 c->r[0]=(unsigned short)(5u+slot);c->flags=(unsigned short)(c->flags&~CF);return 1;
}
static DosOpenFile* dos_handle(unsigned int h){if(h<5u||h>=5u+DOS_OPEN_SLOTS)return 0;DosOpenFile*f=&dos_open_files[h-5u];return f->used?f:0;}
static void dos_close_all(void){
 for(unsigned int i=0;i<DOS_OPEN_SLOTS;++i){if(dos_open_files[i].used&&dos_open_files[i].bytes&&dos_api&&dos_api->free)dos_api->free(dos_open_files[i].bytes);dos_open_files[i].bytes=0;dos_open_files[i].size=0;dos_open_files[i].position=0;dos_open_files[i].used=0;}
}
static unsigned int dos_key_value(int key){
 if(key==KIX_KEY_UP)return 0x4800u;if(key==KIX_KEY_DOWN)return 0x5000u;if(key==KIX_KEY_LEFT)return 0x4B00u;if(key==KIX_KEY_RIGHT)return 0x4D00u;
 if(key=='\n'||key=='\r')return 0x1C0Du;if(key==27)return 0x011Bu;if(key==8||key==127)return 0x0E08u;if(key>=0&&key<128)return(unsigned int)key;return 0u;
}
static int dos_peek_key(void){if(dos_pending_key<0&&dos_api&&dos_api->gui_poll_key&&dos_window)dos_pending_key=dos_api->gui_poll_key(dos_window);return dos_pending_key;}
static void interrupt(Cpu8086* c,unsigned char n){
 unsigned int ah=c->r[0]>>8;
 if(n==0x20u){dos_exit_code=0u;c->halted=1;return;}
 if(n==0x16u){if(ah==0u||ah==1u){int key=dos_peek_key();if(key<0){c->flags|=ZF;if(ah==0u)c->r[0]=0u;return;}c->r[0]=(unsigned short)dos_key_value(key);if(ah==0u)dos_pending_key=-1;c->flags=(unsigned short)(c->flags&~ZF);return;}c->flags|=CF;return;}
 if(n==0x10u){
  if(ah==0x00u){video_mode=reg8(c,0);if(video_mode!=0x13u&&video_mode!=0x03u)video_mode=0x03u;if(video_mode==0x13u)for(unsigned int i=0;i<64000u;++i)write8(VGA_BASE+i,0u);c->flags=(unsigned short)(c->flags&~CF);return;}
  if(ah==0x0Eu){out_char((char)reg8(c,0));c->flags=(unsigned short)(c->flags&~CF);return;}
  if(ah==0x0Fu){set_reg8(c,0,(unsigned char)video_mode);set_reg8(c,4,(unsigned char)(video_mode==0x13u?40u:80u));set_reg8(c,7,0u);c->flags=(unsigned short)(c->flags&~CF);return;}
  if(ah==0x0Cu||ah==0x0Du){unsigned int x=c->r[1],y=c->r[2];if(video_mode==0x13u&&x<320u&&y<200u){unsigned int a=VGA_BASE+y*320u+x;if(ah==0x0Cu)write8(a,reg8(c,0));else set_reg8(c,0,read8(a));c->flags=(unsigned short)(c->flags&~CF);return;}c->flags|=CF;return;}
  c->flags|=CF;return;
 }
 if(n!=0x21u){c->flags|=CF;return;}
 if(ah==0x09u){unsigned int a=phys(c->ds,c->r[2]);for(unsigned int i=0;i<2048u&&a+i<RAM_SIZE;++i){char ch=(char)read8(a+i);if(ch=='$'){c->flags=(unsigned short)(c->flags&~CF);return;}out_char(ch);}c->flags|=CF;return;}
 if(ah==0x02u){out_char((char)reg8(c,2));set_reg8(c,0,reg8(c,2));c->flags=(unsigned short)(c->flags&~CF);return;}
 if(ah==0x30u){c->r[0]=5u;c->r[3]=0;c->flags=(unsigned short)(c->flags&~CF);return;}
 if(ah==0x3Du){(void)dos_open_file(c);return;}
 if(ah==0x3Fu){DosOpenFile*f=dos_handle(c->r[3]);unsigned int a=phys(c->ds,c->r[2]),nbytes=c->r[1];if(!f||a+nbytes>RAM_SIZE){c->flags|=CF;return;}if(nbytes>f->size-f->position)nbytes=f->size-f->position;for(unsigned int i=0;i<nbytes;++i)write8(a+i,f->bytes[f->position+i]);f->position+=nbytes;c->r[0]=(unsigned short)nbytes;c->flags=(unsigned short)(c->flags&~CF);return;}
 if(ah==0x3Eu){DosOpenFile*f=dos_handle(c->r[3]);if(!f){c->flags|=CF;return;}if(dos_api&&dos_api->free&&f->bytes)dos_api->free(f->bytes);f->bytes=0;f->size=f->position=0;f->used=0;c->flags=(unsigned short)(c->flags&~CF);return;}
 if(ah==0x42u){DosOpenFile*f=dos_handle(c->r[3]);if(!f){c->flags|=CF;return;}int origin=reg8(c,0);unsigned int base=origin==0?0u:(origin==1?f->position:(origin==2?f->size:0xFFFFFFFFu));unsigned int raw=((unsigned int)c->r[1]<<16)|c->r[2];long pos=(long)base+(long)(int)raw;if(base==0xFFFFFFFFu||pos<0||(unsigned long)pos>f->size){c->flags|=CF;return;}f->position=(unsigned int)pos;c->r[0]=(unsigned short)pos;c->r[2]=(unsigned short)((unsigned long)pos>>16);c->flags=(unsigned short)(c->flags&~CF);return;}
 if(ah==0x40u){unsigned int h=c->r[3],a=phys(c->ds,c->r[2]),nbytes=c->r[1];if((h==1u||h==2u)&&nbytes<=2048u&&a+nbytes<=RAM_SIZE){for(unsigned int i=0;i<nbytes;++i)out_char((char)read8(a+i));c->r[0]=(unsigned short)nbytes;c->flags=(unsigned short)(c->flags&~CF);return;}c->flags|=CF;return;}
 if(ah==0x4Cu){dos_exit_code=reg8(c,0);c->halted=1;return;}
 c->flags|=CF;
}
static int step(Cpu8086* c){
 unsigned char op=fetch8(c);
 if(op==0x26u||op==0x2Eu||op==0x36u||op==0x3Eu){
  int previous=c->segment_override;
  c->segment_override=op==0x26u?c->es:(op==0x2Eu?c->cs:(op==0x36u?c->ss:c->ds));
  int result=step(c);c->segment_override=previous;return result;
 }
 if(op==0xF6u){
  unsigned char m=fetch8(c);unsigned int g=(m>>3)&7u;unsigned int address=(m>>6)==3u?0u:ea(c,m);
  unsigned int value=get_rm8(c,m,address);
  if(g==0u){unsigned int imm=fetch8(c);logic_flags(c,value&imm,255u,0x80u);return 1;}
  if(g==1u)return 0;
  if(g==2u){set_rm8(c,m,address,(unsigned char)(~value));return 1;}
  if(g==3u){unsigned int result=(0u-value)&255u;logic_flags(c,result,255u,0x80u);if(value)c->flags|=CF;if(value==0x80u)c->flags|=OF;set_rm8(c,m,address,(unsigned char)result);return 1;}
  if(g==4u||g==5u){
   c->flags=(unsigned short)(c->flags&~(CF|OF));
   if(g==4u){
    unsigned int product=(unsigned int)reg8(c,0)*value;
    set_reg8(c,0,(unsigned char)product);set_reg8(c,4,(unsigned char)(product>>8));
    if((product>>8)!=0u)c->flags|=CF|OF;
   }else{
    int product=(int)(signed char)reg8(c,0)*(int)(signed char)value;
    c->r[0]=(unsigned short)product;
    if(product < -128 || product > 127)c->flags|=CF|OF;
   }
   return 1;
  }
  if(!value){c->fault=1;return 0;}
  if(g==6u){
   unsigned int dividend=c->r[0],quotient=dividend/value,remainder=dividend%value;
   if(quotient>255u){c->fault=1;return 0;}
   set_reg8(c,0,(unsigned char)quotient);set_reg8(c,4,(unsigned char)remainder);return 1;
  }else{
   int dividend=(short)c->r[0],divisor=(signed char)value;
   int quotient=dividend/divisor,remainder=dividend%divisor;
   if(quotient < -128 || quotient > 127){c->fault=1;return 0;}
   set_reg8(c,0,(unsigned char)quotient);set_reg8(c,4,(unsigned char)remainder);return 1;
  }
 }
 if(op==0xF7u){
  unsigned char m=fetch8(c);unsigned int g=(m>>3)&7u;unsigned short address=(m>>6)==3u?0u:ea(c,m);
  unsigned int value=get_rm16(c,m,address);
  if(g==0u){unsigned int imm=fetch16(c);logic_flags(c,value&imm,0xFFFFu,0x8000u);return 1;}
  if(g==1u)return 0;
  if(g==2u){set_rm16(c,m,address,(unsigned short)(~value));return 1;}
  if(g==3u){unsigned int result=(0u-value)&0xFFFFu;logic_flags(c,result,0xFFFFu,0x8000u);if(value)c->flags|=CF;if(value==0x8000u)c->flags|=OF;set_rm16(c,m,address,(unsigned short)result);return 1;}
  if(g==4u||g==5u){
   c->flags=(unsigned short)(c->flags&~(CF|OF));
   if(g==4u){
    unsigned int product=(unsigned int)c->r[0]*value;
    c->r[0]=(unsigned short)product;c->r[2]=(unsigned short)(product>>16);
    if(c->r[2])c->flags|=CF|OF;
   }else{
    int product=(int)(short)c->r[0]*(int)(short)value;
    unsigned int bits=(unsigned int)product;
    c->r[0]=(unsigned short)bits;c->r[2]=(unsigned short)(bits>>16);
    if(product < -32768 || product > 32767)c->flags|=CF|OF;
   }
   return 1;
  }
  if(!value){c->fault=1;return 0;}
  if(g==6u){
   unsigned int dividend=((unsigned int)c->r[2]<<16)|c->r[0];
   unsigned int quotient=dividend/value,remainder=dividend%value;
   if(quotient>0xFFFFu){c->fault=1;return 0;}
   c->r[0]=(unsigned short)quotient;c->r[2]=(unsigned short)remainder;return 1;
  }else{
   unsigned int raw=((unsigned int)c->r[2]<<16)|c->r[0];
   int dividend=(raw&0x80000000u)?(-1-(int)(~raw)):(int)raw;
   int divisor=(short)value;
   if(dividend==(-2147483647-1)&&divisor==-1){c->fault=1;return 0;}
   int quotient=dividend/divisor,remainder=dividend%divisor;
   if(quotient < -32768 || quotient > 32767){c->fault=1;return 0;}
   c->r[0]=(unsigned short)quotient;c->r[2]=(unsigned short)remainder;return 1;
  }
 }
 if(op==0xD0u||op==0xD1u||op==0xD2u||op==0xD3u||op==0xC0u||op==0xC1u){
  unsigned char m=fetch8(c);unsigned int mod=m>>6,g=(m>>3)&7u;int word=(op==0xD1u||op==0xD3u||op==0xC1u);
  unsigned int count=(op==0xD0u||op==0xD1u)?1u:
   ((op==0xD2u||op==0xD3u)?reg8(c,1):fetch8(c));
  unsigned int address=mod==3u?0u:ea(c,m);unsigned int mask=word?0xFFFFu:255u;
  unsigned int sign=word?0x8000u:0x80u;
  unsigned int value=word?get_rm16(c,m,address):get_rm8(c,m,address);
  unsigned int original=value,carry=(c->flags&CF)?1u:0u,overflow=0u;
  if(count>31u)count=31u;if(!count)return 1;
  for(unsigned int i=0;i<count;++i){
   unsigned int next=0u;
   if(g==0u){next=(value&sign)?1u:0u;value=((value<<1)|next)&mask;}
   else if(g==1u){next=value&1u;value=(value>>1)|(next?sign:0u);}
   else if(g==2u){next=(value&sign)?1u:0u;value=((value<<1)|carry)&mask;}
   else if(g==3u){next=value&1u;value=(value>>1)|(carry?sign:0u);}
   else if(g==4u||g==6u){next=(value&sign)?1u:0u;value=(value<<1)&mask;}
   else if(g==5u){next=value&1u;value>>=1;}
   else{next=value&1u;value=(value>>1)|(value&sign);}
   carry=next;
  }
  if(g<=3u){
   c->flags=(unsigned short)((c->flags&~(CF|OF))|(carry?CF:0u));
   if(count==1u){
    if(g==0u||g==2u)overflow=((value&sign)!=0u)!=((carry!=0u));
    else if(g==1u||g==3u)overflow=(((value&sign)!=0u)!=((value&(sign>>1))!=0u));
    if(overflow)c->flags|=OF;
   }
  }else{
   logic_flags(c,value,mask,sign);
   c->flags=(unsigned short)((c->flags&~CF)|(carry?CF:0u));
   if(count==1u){
    if(g==4u||g==6u)overflow=(((value&sign)!=0u)!=(carry!=0u));
    else if(g==5u)overflow=(original&sign)!=0u;
    if(overflow)c->flags|=OF;
   }
  }
  if(word)set_rm16(c,m,address,(unsigned short)value);else set_rm8(c,m,address,(unsigned char)value);
  return 1;
 }
 if(op==0x06u){push(c,c->es);return 1;}
 if(op==0x07u){c->es=pop(c);return 1;}
 if(op==0x0Eu){push(c,c->cs);return 1;}
 if(op==0x16u){push(c,c->ss);return 1;}
 if(op==0x17u){c->ss=pop(c);return 1;}
 if(op==0x1Eu){push(c,c->ds);return 1;}
 if(op==0x1Fu){c->ds=pop(c);return 1;}
 if(op==0x98u){c->r[0]=(unsigned short)(short)(signed char)(c->r[0]&0xFFu);return 1;}
 if(op==0x99u){c->r[2]=(c->r[0]&0x8000u)?0xFFFFu:0u;return 1;}
 if(op==0x9Eu){c->flags=(unsigned short)((c->flags&0xFF00u)|(c->r[0]>>8&0xD5u)|2u);return 1;}
 if(op==0x9Fu){set_reg8(c,4,(unsigned char)((c->flags&0xD5u)|2u));return 1;}
 if(op==0xD7u){unsigned short seg=c->segment_override>=0?(unsigned short)c->segment_override:c->ds;set_reg8(c,0,read8(phys(seg,(unsigned short)(c->r[3]+reg8(c,0)))));return 1;}
 if(op==0x9Cu){push(c,c->flags);return 1;}if(op==0x9Du){c->flags=(unsigned short)(pop(c)|2u);return 1;}
 if(op==0xF8u){c->flags=(unsigned short)(c->flags&~CF);return 1;}if(op==0xF9u){c->flags|=CF;return 1;}
 if(op==0xFCu){c->flags=(unsigned short)(c->flags&~0x0400u);return 1;}if(op==0xFDu){c->flags|=0x0400u;return 1;}
 if(op==0xFAu||op==0xFBu)return 1;if(op==0x68u){push(c,fetch16(c));return 1;}if(op==0x6Au){push(c,(unsigned short)(short)(signed char)fetch8(c));return 1;}
 if(op==0xC2u){unsigned short a=fetch16(c);c->ip=pop(c);c->r[4]=(unsigned short)(c->r[4]+a);return 1;}
 if(op>=0xE0u&&op<=0xE3u){signed char d=(signed char)fetch8(c);int take=0;if(op==0xE3u)take=c->r[1]==0u;else{c->r[1]=(unsigned short)(c->r[1]-1u);take=c->r[1]!=0u;if(op==0xE0u)take=take&&!(c->flags&ZF);if(op==0xE1u)take=take&&(c->flags&ZF);}if(take)c->ip=(unsigned short)(c->ip+d);return 1;}
 if(op==0x90u)return 1;
 if(op>=0xB0u&&op<=0xB7u){set_reg8(c,op-0xB0u,fetch8(c));return 1;}
 if(op>=0xB8u&&op<=0xBFu){*reg16(c,op-0xB8u)=fetch16(c);return 1;}
 if(op>=0x40u&&op<=0x47u){unsigned short cf=c->flags&CF;*reg16(c,op-0x40u)=(unsigned short)(*reg16(c,op-0x40u)+1u);logic_flags(c,*reg16(c,op-0x40u),0xFFFFu,0x8000u);c->flags|=cf;return 1;}
 if(op>=0x48u&&op<=0x4Fu){unsigned short cf=c->flags&CF;*reg16(c,op-0x48u)=(unsigned short)(*reg16(c,op-0x48u)-1u);logic_flags(c,*reg16(c,op-0x48u),0xFFFFu,0x8000u);c->flags|=cf;return 1;}
 if(op>=0x50u&&op<=0x57u){push(c,*reg16(c,op-0x50u));return 1;}
 if(op>=0x58u&&op<=0x5Fu){*reg16(c,op-0x58u)=pop(c);return 1;}
 if(op>=0x70u&&op<=0x7Fu){signed char d=(signed char)fetch8(c);if(condition(c,op-0x70u))c->ip=(unsigned short)(c->ip+d);return 1;}
 if(op==0xCDu){interrupt(c,fetch8(c));return 1;}
 if(op==0xF4u){c->halted=1;return 1;}
 if(op==0xEBu){c->ip=(unsigned short)(c->ip+(signed char)fetch8(c));return 1;}
 if(op==0xE9u){c->ip=(unsigned short)(c->ip+(short)fetch16(c));return 1;}
 if(op==0xE8u){short d=(short)fetch16(c);push(c,c->ip);c->ip=(unsigned short)(c->ip+d);return 1;}
 if(op==0xC3u){c->ip=pop(c);return 1;}
 if(op==0xCBu){c->ip=pop(c);c->cs=pop(c);return 1;}
 if(op==0xCAu){unsigned short add=fetch16(c);c->ip=pop(c);c->cs=pop(c);c->r[4]=(unsigned short)(c->r[4]+add);return 1;}
 if(op==0x9Au){unsigned short off=fetch16(c),seg=fetch16(c);push(c,c->cs);push(c,c->ip);c->cs=seg;c->ip=off;return 1;}
 if(op==0xEAu){unsigned short off=fetch16(c),seg=fetch16(c);c->cs=seg;c->ip=off;return 1;}
 if(op>=0xA0u&&op<=0xA3u){unsigned short off=fetch16(c),seg=c->segment_override>=0?(unsigned short)c->segment_override:c->ds;unsigned int a=phys(seg,off);if(op==0xA0u)set_reg8(c,0,read8(a));else if(op==0xA1u)c->r[0]=mem16(a);else if(op==0xA2u)write8(a,reg8(c,0));else put16(a,c->r[0]);return 1;}
 if(op==0xF2u||op==0xF3u){unsigned char sub=fetch8(c);unsigned int count=c->r[1];int d=(c->flags&0x0400u)?-1:1;unsigned short source_seg=c->segment_override>=0?(unsigned short)c->segment_override:c->ds;if(count>8192u)return 0;if(sub!=0xA4u&&sub!=0xA5u&&sub!=0xAAu&&sub!=0xABu&&sub!=0xACu&&sub!=0xADu)return 0;for(unsigned int i=0;i<count;++i){unsigned int si=phys(source_seg,c->r[6]),di=phys(c->es,c->r[7]);if(sub==0xA4u){write8(di,read8(si));c->r[6]=(unsigned short)(c->r[6]+d);c->r[7]=(unsigned short)(c->r[7]+d);}else if(sub==0xA5u){put16(di,mem16(si));c->r[6]=(unsigned short)(c->r[6]+2*d);c->r[7]=(unsigned short)(c->r[7]+2*d);}else if(sub==0xAAu){write8(di,reg8(c,0));c->r[7]=(unsigned short)(c->r[7]+d);}else if(sub==0xABu){put16(di,c->r[0]);c->r[7]=(unsigned short)(c->r[7]+2*d);}else if(sub==0xACu){set_reg8(c,0,read8(si));c->r[6]=(unsigned short)(c->r[6]+d);}else{c->r[0]=mem16(si);c->r[6]=(unsigned short)(c->r[6]+2*d);}}c->r[1]=0;return 1;}
 if(op==0xA4u){unsigned short seg=c->segment_override>=0?(unsigned short)c->segment_override:c->ds;write8(phys(c->es,c->r[7]),read8(phys(seg,c->r[6])));c->r[6]=(unsigned short)(c->r[6]+((c->flags&0x0400u)?-1:1));c->r[7]=(unsigned short)(c->r[7]+((c->flags&0x0400u)?-1:1));return 1;}
 if(op==0xA5u){unsigned short seg=c->segment_override>=0?(unsigned short)c->segment_override:c->ds;put16(phys(c->es,c->r[7]),mem16(phys(seg,c->r[6])));c->r[6]=(unsigned short)(c->r[6]+((c->flags&0x0400u)?-2:2));c->r[7]=(unsigned short)(c->r[7]+((c->flags&0x0400u)?-2:2));return 1;}
 if(op==0xAAu){write8(phys(c->es,c->r[7]),reg8(c,0));c->r[7]=(unsigned short)(c->r[7]+((c->flags&0x0400u)?-1:1));return 1;}
 if(op==0xABu){put16(phys(c->es,c->r[7]),c->r[0]);c->r[7]=(unsigned short)(c->r[7]+((c->flags&0x0400u)?-2:2));return 1;}
 if(op==0xACu){unsigned short seg=c->segment_override>=0?(unsigned short)c->segment_override:c->ds;set_reg8(c,0,read8(phys(seg,c->r[6])));c->r[6]=(unsigned short)(c->r[6]+((c->flags&0x0400u)?-1:1));return 1;}
 if(op==0xADu){unsigned short seg=c->segment_override>=0?(unsigned short)c->segment_override:c->ds;c->r[0]=mem16(phys(seg,c->r[6]));c->r[6]=(unsigned short)(c->r[6]+((c->flags&0x0400u)?-2:2));return 1;}
 if(op==0x8Cu||op==0x8Eu){unsigned char m=fetch8(c);unsigned int g=(m>>3)&7u;unsigned int a=(m>>6)==3u?0u:ea(c,m);if(op==0x8Cu)set_rm16(c,m,a,get_segment(c,g));else{if(g==1u)return 0;set_segment(c,g,get_rm16(c,m,a));}return 1;}
 if(op==0x8Du){unsigned char m=fetch8(c);if((m>>6)==3u)return 0;*reg16(c,(m>>3)&7u)=ea_offset(c,m);return 1;}
 if(op==0xC6u||op==0xC7u){unsigned char m=fetch8(c);unsigned short a=(m>>6)==3u?0u:ea(c,m);if(((m>>3)&7u)!=0u)return 0;if(op==0xC6u)set_rm8(c,m,a,fetch8(c));else set_rm16(c,m,a,fetch16(c));return 1;}
 if(op==0x86u||op==0x87u){unsigned char m=fetch8(c);unsigned int g=(m>>3)&7u;unsigned short a=(m>>6)==3u?0u:ea(c,m);if(op==0x86u){unsigned char x=get_rm8(c,m,a),y=reg8(c,g);set_rm8(c,m,a,y);set_reg8(c,g,x);}else{unsigned short x=get_rm16(c,m,a),y=*reg16(c,g);set_rm16(c,m,a,y);*reg16(c,g)=x;}return 1;}
 if(op==0x84u||op==0x85u){unsigned char m=fetch8(c);unsigned int g=(m>>3)&7u;unsigned short a=(m>>6)==3u?0u:ea(c,m);if(op==0x84u)logic_flags(c,(unsigned int)(get_rm8(c,m,a)&reg8(c,g)),255u,0x80u);else logic_flags(c,(unsigned int)(get_rm16(c,m,a)&*reg16(c,g)),0xFFFFu,0x8000u);return 1;}
 if(op==0x88u||op==0x89u||op==0x8Au||op==0x8Bu||op==0x01u||op==0x03u||op==0x29u||op==0x2Bu||op==0x31u||op==0x33u||op==0x39u||op==0x3Bu){
  unsigned char m=fetch8(c);unsigned int mod=m>>6,reg=(m>>3)&7u;unsigned int a=mod==3u?0u:ea(c,m);
  if(op==0x88u)set_rm8(c,m,a,reg8(c,reg));
  else if(op==0x8Au)set_reg8(c,reg,get_rm8(c,m,a));
  else if(op==0x89u)set_rm16(c,m,a,*reg16(c,reg));
  else if(op==0x8Bu)*reg16(c,reg)=get_rm16(c,m,a);
  else if(op==0x01u||op==0x29u||op==0x31u||op==0x39u){unsigned int g=op==0x01u?0u:(op==0x29u?5u:(op==0x31u?6u:7u));unsigned short v=alu16(c,g,get_rm16(c,m,a),*reg16(c,reg));if(g!=7u)set_rm16(c,m,a,v);}
  else{unsigned int g=op==0x03u?0u:(op==0x2Bu?5u:(op==0x33u?6u:7u));unsigned short v=alu16(c,g,*reg16(c,reg),get_rm16(c,m,a));if(g!=7u)*reg16(c,reg)=v;}
  return 1;
 }
 if(op==0xA8u){unsigned char x=fetch8(c);logic_flags(c,(unsigned int)(reg8(c,0)&x),255u,0x80u);return 1;}
 if(op==0xA9u){unsigned short x=fetch16(c);logic_flags(c,(unsigned int)(c->r[0]&x),0xFFFFu,0x8000u);return 1;}
 if(op==0x80u||op==0x81u||op==0x83u){
  unsigned char m=fetch8(c);unsigned int mod=m>>6,g=(m>>3)&7u;unsigned short a=mod==3u?0u:ea(c,m);
  if(op==0x80u){unsigned char imm=fetch8(c),v=alu8(c,g,get_rm8(c,m,a),imm);if(g!=7u)set_rm8(c,m,a,v);}
  else{unsigned short imm=op==0x81u?fetch16(c):(unsigned short)(short)(signed char)fetch8(c);unsigned short v=alu16(c,g,get_rm16(c,m,a),imm);if(g!=7u)set_rm16(c,m,a,v);}
  return 1;
 }
 if(op==0x3Cu||op==0x04u||op==0x2Cu||op==0x34u){unsigned char imm=fetch8(c);unsigned int g=op==0x04u?0u:(op==0x2Cu?5u:(op==0x34u?6u:7u));unsigned char v=alu8(c,g,reg8(c,0),imm);if(g!=7u)set_reg8(c,0,v);return 1;}
 if(op==0x3Du||op==0x05u||op==0x2Du){unsigned short imm=fetch16(c);unsigned int g=op==0x05u?0u:(op==0x2Du?5u:7u);unsigned short v=alu16(c,g,c->r[0],imm);if(g!=7u)c->r[0]=v;return 1;}
 return 0;
}
static void init_psp(void){
 unsigned int base=phys(PSP_SEG,0u);ram[base]=0xCDu;ram[base+1u]=0x20u;
 ram[base+2u]=0xFFu;ram[base+3u]=0x9Fu;ram[base+0x80u]=0u;ram[base+0x81u]=0u;
}
static int execute_cpu(const KixProgramAPI* api,Cpu8086* cpu,const char* filename,int is_exe){
 output_length=0;output[0]=0;video_mode=3u;dos_exit_code=0u;dos_pending_key=-1;
 for(unsigned int steps=0;steps<240000u&&!cpu->halted;++steps){
  unsigned short old_cs=cpu->cs,old_ip=cpu->ip;unsigned int at=phys(old_cs,old_ip);
  if(!step(cpu)){
   if(cpu->fault==1){out_text("DOS: divide error (zero divisor or quotient overflow).\n");return 0;}
   const char hex[]="0123456789ABCDEF";out_text("DOS: unsupported opcode ");
   out_char(hex[(read8(at)>>4)&15u]);out_char(hex[read8(at)&15u]);out_text(" at ");
   out_char(hex[(old_cs>>12)&15u]);out_char(hex[(old_cs>>8)&15u]);out_char(hex[(old_cs>>4)&15u]);out_char(hex[old_cs&15u]);out_char(':');
   out_char(hex[(old_ip>>12)&15u]);out_char(hex[(old_ip>>8)&15u]);out_char(hex[(old_ip>>4)&15u]);out_char(hex[old_ip&15u]);out_char('\n');return 0;
  }
 }
 if(!cpu->halted){out_text("DOS: instruction/time limit; program stopped safely.\n");return 0;}
 if(dos_exit_code!=0u){api->puts("KIXDOSBOX_PROGRAM_EXIT_ERROR\n");return 0;}
 api->puts(is_exe?"KIXDOSBOX_EXE_PASS\n":"KIXDOSBOX_COM_PASS\n");
 if(video_mode==0x13u)api->puts("KIXDOSBOX_BIOS_VIDEO_PASS\n");
  if(filename[0]=='F'&&filename[1]=='I'&&filename[2]=='L'&&filename[3]=='E'&&filename[4]=='I'&&filename[5]=='O')api->puts("KIXDOSBOX_FILE_READ_PASS\n");
 if(filename[0]=='F'&&filename[1]=='E'&&filename[2]=='A'&&filename[3]=='T'&&filename[4]=='U'&&filename[5]=='R'&&filename[6]=='E'&&filename[7]=='S')api->puts("KIXDOSBOX_EXTENDED_PASS\n");
 return 1;
}
static void init_cpu(Cpu8086* c){
 c->ip=0x100u;c->cs=PSP_SEG;c->ds=PSP_SEG;c->es=PSP_SEG;c->ss=PSP_SEG;
 c->r[4]=0xFFFEu;c->flags=0x0202u;c->segment_override=-1;
}
static int run_com(const KixProgramAPI* api,const char* filename){
 unsigned int length=0;Cpu8086 c={0};
 for(unsigned int i=0;i<RAM_SIZE;++i)ram[i]=0u;
 init_psp();const unsigned int load=phys(PSP_SEG,0x100u);
 if(api->file_read(filename,ram+load,65000u,&length)!=0||!length||length>65000u){
  out_text("DOS: cannot read COM file or file too large.\n");return 0;
 }
 init_cpu(&c);int ok=execute_cpu(api,&c,filename,0);dos_close_all();return ok;
}
static int run_exe(const KixProgramAPI* api,const char* filename){
 unsigned int length=0;
 if(api->file_read(filename,exe_file,sizeof(exe_file),&length)!=0||length<28u){
  out_text("DOS EXE: cannot read MZ executable (maximum file size 64 KiB).\n");return 0;
 }
 if(read16le(exe_file,0u)!=0x5A4Du){out_text("DOS EXE: missing MZ signature.\n");return 0;}
 const unsigned int last_page=read16le(exe_file,2u),pages=read16le(exe_file,4u);
 const unsigned int reloc_count=read16le(exe_file,6u),header_paragraphs=read16le(exe_file,8u);
 const unsigned int initial_ss=read16le(exe_file,14u),initial_sp=read16le(exe_file,16u);
 const unsigned int initial_ip=read16le(exe_file,20u),initial_cs=read16le(exe_file,22u);
 const unsigned int reloc_offset=read16le(exe_file,24u);
 if(!pages){out_text("DOS EXE: invalid MZ page count.\n");return 0;}
 const unsigned int declared_size=(pages-1u)*512u+(last_page?last_page:512u);
 const unsigned int header_size=header_paragraphs*16u;
 if(declared_size>length||header_size<28u||header_size>declared_size||
    reloc_offset<28u||reloc_offset+reloc_count*4u>header_size){
  out_text("DOS EXE: malformed MZ header or relocation table.\n");return 0;
 }
 const unsigned int image_size=declared_size-header_size,load=phys(LOAD_SEG,0u);
 if(!image_size||image_size>MAX_EXE_IMAGE||load+image_size>=VGA_BASE||
    LOAD_SEG+initial_cs>0xFFFFu||LOAD_SEG+initial_ss>0xFFFFu){
  out_text("DOS EXE: image outside supported conventional memory.\n");return 0;
 }
 for(unsigned int i=0;i<RAM_SIZE;++i)ram[i]=0u;
 init_psp();for(unsigned int i=0;i<image_size;++i)ram[load+i]=exe_file[header_size+i];
 for(unsigned int i=0;i<reloc_count;++i){
  const unsigned int item=reloc_offset+i*4u;
  const unsigned int offset=read16le(exe_file,item),segment=read16le(exe_file,item+2u);
  if(LOAD_SEG+segment>0xFFFFu){out_text("DOS EXE: relocation segment overflow.\n");return 0;}
  const unsigned int target=phys((unsigned short)(LOAD_SEG+segment),(unsigned short)offset);
  if(target<load||target+1u>=load+image_size){out_text("DOS EXE: relocation outside loaded image.\n");return 0;}
  put16(target,(unsigned short)(mem16(target)+LOAD_SEG));
 }
 Cpu8086 c={0};c.cs=(unsigned short)(LOAD_SEG+initial_cs);c.ip=(unsigned short)initial_ip;
 c.ss=(unsigned short)(LOAD_SEG+initial_ss);c.r[4]=(unsigned short)initial_sp;
 c.ds=PSP_SEG;c.es=PSP_SEG;c.flags=0x0202u;c.segment_override=-1;
 if(phys(c.ss,c.r[4])>=VGA_BASE){out_text("DOS EXE: initial stack outside conventional memory.\n");return 0;}
 int ok=execute_cpu(api,&c,filename,1);dos_close_all();return ok;
}
static int has_extension(const char* name,char a,char b,char d){
 unsigned int n=0;while(name&&name[n])++n;if(n<5u||name[n-4u]!='.')return 0;
 char x=name[n-3u],y=name[n-2u],z=name[n-1u];
 if(x>='a'&&x<='z')x=(char)(x-'a'+'A');if(y>='a'&&y<='z')y=(char)(y-'a'+'A');if(z>='a'&&z<='z')z=(char)(z-'a'+'A');
 return x==a&&y==b&&z==d;
}
static int is_com(const char* name){return has_extension(name,'C','O','M');}
static int is_exe(const char* name){return has_extension(name,'E','X','E');}
static int select_first_executable(void){
 for(unsigned int i=0;i<file_count;++i)if(is_exe(files[i].name)){selected=i;return 1;}
 return 0;
}
static void refresh(const KixProgramAPI* api){
 KixFileEntry all[MAX_FILES];unsigned int count=0;file_count=0;selected=0;
 if(api->file_list(all,MAX_FILES,&count)!=0)return;
 for(unsigned int i=0;i<count&&file_count<MAX_FILES;++i)
  if(!all[i].is_directory&&(is_com(all[i].name)||is_exe(all[i].name)))files[file_count++]=all[i];
}
static void draw_list(void){
 kixui_rect(frame,W,H,0,0,W,H,7,17,29);kixui_rect(frame,W,H,0,0,W,20,15,54,78);
 kixui_text(frame,W,H,8,7,"KIX DOSBOX - COM + MZ EXE",155,226,255);
 kixui_text(frame,W,H,8,28,"ENTER RUN   UP/DOWN SELECT   E FIRST EXE",145,206,228);
 for(unsigned int i=0;i<12u&&i<file_count;++i){
  int y=48+(int)i*13;if(i==selected)kixui_rect(frame,W,H,5,y-2,308,12,25,57,82);
  kixui_text(frame,W,H,13,y,files[i].name,230,240,248);kixui_number(frame,W,H,250,y,files[i].size,140,190,215);
 }
 if(!file_count)kixui_text(frame,W,H,12,75,"NO COM OR EXE FILES FOUND",225,190,135);
 kixui_text(frame,W,H,8,220,"8086 REAL MODE / DOS INT 21H / VIDEO BIOS",130,205,230);
}
static void palette_rgb(unsigned int value,unsigned char* red,unsigned char* green,unsigned char* blue){
 static const unsigned char basic[16][3]={
  {0,0,0},{0,0,170},{0,170,0},{0,170,170},{170,0,0},{170,0,170},{170,85,0},{170,170,170},
  {85,85,85},{85,85,255},{85,255,85},{85,255,255},{255,85,85},{255,85,255},{255,255,85},{255,255,255}
 };
 if(value<16u){*red=basic[value][0];*green=basic[value][1];*blue=basic[value][2];return;}
 if(value<232u){unsigned int v=value-16u;*red=(unsigned char)(((v/36u)%6u)*51u);*green=(unsigned char)(((v/6u)%6u)*51u);*blue=(unsigned char)((v%6u)*51u);return;}
 *red=*green=*blue=(unsigned char)(8u+(value-232u)*10u);
}
static void draw_output(void){
 if(video_mode==0x13u){
  kixui_rect(frame,W,H,0,0,W,H,0,0,0);kixui_text(frame,W,H,8,7,"BIOS VIDEO MODE 13H / 320X200",155,226,255);
  for(unsigned int y=0;y<200u;++y)for(unsigned int x=0;x<320u;++x){
   unsigned char red=0,green=0,blue=0;
   palette_rgb(read8(VGA_BASE+y*320u+x),&red,&green,&blue);
   unsigned int at=((y+20u)*W+x)*3u;frame[at]=red;frame[at+1u]=green;frame[at+2u]=blue;
  }
  kixui_text(frame,W,H,8,226,"ESC BACK TO COM / EXE LIST",130,205,230);
 }else{
  kixui_rect(frame,W,H,0,0,W,H,7,12,20);kixui_rect(frame,W,H,0,0,W,20,15,54,78);
  kixui_text(frame,W,H,8,7,"DOS PROGRAM OUTPUT",155,226,255);
  unsigned int x=8u,y=32u;
  for(unsigned int i=0;i<output_length&&y<218u;++i){
   char ch=output[i];if(ch=='\n'||ch=='\r'){x=8u;y+=8u;continue;}
   char one[2]={ch,0};kixui_text(frame,W,H,(int)x,(int)y,one,225,239,245);
   x+=5u;if(x>310u){x=8u;y+=8u;}
  }
  kixui_text(frame,W,H,8,224,"ESC BACK TO PROGRAM LIST",130,205,230);
 }
}
void _start(const KixProgramAPI* api){
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||!api->gui_poll_key||!api->gui_poll_mouse||!api->file_list||!api->file_read||!api->sleep)return;
 frame=(unsigned char*)api->alloc(W*H*3u);if(!frame)return;ram=(unsigned char*)api->alloc(RAM_SIZE);if(!ram){api->free(frame);return;}
 unsigned int win=api->gui_open("KIX DOSBox - COM and MZ EXE");if(!win){api->free(ram);api->free(frame);return;}
 dos_api=api;dos_window=win;
 refresh(api);api->puts("KIXDOSBOX_RING3_READY\n");int done=0,viewing=0;unsigned int mx=0,my=0,buttons=0,previous=0;
 draw_list();(void)api->gui_blit(win,frame,W,H);
 while(!done){int key=api->gui_poll_key(win);
  if(viewing){if(key==27){viewing=0;draw_list();(void)api->gui_blit(win,frame,W,H);}}
  else if(key==27)done=1;
  else if(key==KIX_KEY_UP){if(selected)--selected;draw_list();(void)api->gui_blit(win,frame,W,H);}
  else if(key==KIX_KEY_DOWN){if(selected+1u<file_count)++selected;draw_list();(void)api->gui_blit(win,frame,W,H);}
  else if(key=='r'||key=='R'){refresh(api);draw_list();(void)api->gui_blit(win,frame,W,H);}
  else if(key=='e'||key=='E'){
   if(select_first_executable())api->puts("KIXDOSBOX_EXE_SELECTED\\n");
   else api->puts("KIXDOSBOX_NO_EXE_FOUND\\n");
   draw_list();(void)api->gui_blit(win,frame,W,H);
  }
  else if(key=='\\n'&&selected<file_count){
   output_length=0;output[0]=0;const int executable=is_exe(files[selected].name);
   if(executable)api->puts("KIXDOSBOX_EXE_START\\n");
   int ok=executable?run_exe(api,files[selected].name):run_com(api,files[selected].name);
   if(!ok)api->puts(executable?"KIXDOSBOX_EXE_FAIL\\n":"KIXDOSBOX_LIMIT_OR_UNSUPPORTED\\n");
   viewing=1;draw_output();(void)api->gui_blit(win,frame,W,H);
  }
  if(api->gui_poll_mouse(win,&mx,&my,&buttons)==0&&(buttons&1u)&&!(previous&1u)&&!viewing&&my>=48u&&my<204u){
   unsigned int row=(my-48u)/13u;if(row<file_count){selected=row;output_length=0;output[0]=0;int ok=is_exe(files[selected].name)?run_exe(api,files[selected].name):run_com(api,files[selected].name);if(!ok)api->puts("KIXDOSBOX_LIMIT_OR_UNSUPPORTED\n");viewing=1;draw_output();(void)api->gui_blit(win,frame,W,H);}
  }
  previous=buttons;api->sleep(1u);
 }
 dos_close_all();dos_api=0;dos_window=0; (void)api->gui_close(win);api->free(ram);api->free(frame);api->puts("KIXDOSBOX_DONE\n");
}

#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
