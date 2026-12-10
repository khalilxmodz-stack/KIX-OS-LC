#ifndef KIX_UI_H
#define KIX_UI_H
static const unsigned char kixui_font[36][5]={
 {2,5,7,5,5},{6,5,6,5,6},{3,4,4,4,3},{6,5,5,5,6},{7,4,6,4,7},{7,4,6,4,4},
 {3,4,5,5,3},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,2},{5,5,6,5,5},{4,4,4,4,7},
 {5,7,7,5,5},{5,7,7,7,5},{2,5,5,5,2},{6,5,6,4,4},{2,5,5,7,3},{6,5,6,5,5},
 {3,4,2,1,6},{7,2,2,2,2},{5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},
 {5,5,2,2,2},{7,1,2,4,7},{7,5,5,5,7},{2,6,2,2,7},{6,1,2,4,7},{6,1,2,1,6},
 {5,5,7,1,1},{7,4,6,1,6},{3,4,7,5,7},{7,1,2,2,2},{7,5,7,5,7},{7,5,7,1,6}
};
static inline void kixui_pixel(unsigned char* p,unsigned int w,unsigned int h,int x,int y,
                        unsigned char r,unsigned char g,unsigned char b){
 if(x<0||y<0||(unsigned int)x>=w||(unsigned int)y>=h)return;
 unsigned int at=((unsigned int)y*w+(unsigned int)x)*3u;p[at]=r;p[at+1u]=g;p[at+2u]=b;
}
static inline void kixui_rect(unsigned char* p,unsigned int w,unsigned int h,int x,int y,int rw,int rh,
                       unsigned char r,unsigned char g,unsigned char b){
 if(rw<=0||rh<=0)return;
 for(int yy=y;yy<y+rh;++yy)for(int xx=x;xx<x+rw;++xx)kixui_pixel(p,w,h,xx,yy,r,g,b);
}
static inline unsigned int kixui_next_codepoint(const char** text){
 const unsigned char* p=(const unsigned char*)*text;
 unsigned int cp=0,need=0;
 if(!p||!*p)return 0;
 if(p[0]<0x80u){cp=p[0];*text+=1;return cp;}
 if(p[0]>=0xC2u&&p[0]<=0xDFu){cp=p[0]&0x1Fu;need=1u;}
 else if(p[0]>=0xE0u&&p[0]<=0xEFu){cp=p[0]&0x0Fu;need=2u;}
 else if(p[0]>=0xF0u&&p[0]<=0xF4u){cp=p[0]&0x07u;need=3u;}
 else{*text+=1;return 0xFFFDu;}
 for(unsigned int i=1u;i<=need;++i){
  if(!p[i]||(p[i]&0xC0u)!=0x80u){*text+=1;return 0xFFFDu;}
  cp=(cp<<6)|(p[i]&0x3Fu);
 }
 *text+=need+1u;
 if((need==1u&&cp<0x80u)||(need==2u&&cp<0x800u)||(need==3u&&cp<0x10000u)||
    cp>0x10FFFFu||(cp>=0xD800u&&cp<=0xDFFFu))return 0xFFFDu;
 return cp;
}
static inline int kixui_glyph(unsigned int cp){
 if(cp>='a'&&cp<='z')cp=(unsigned int)(cp-'a'+'A');
 switch(cp){
  case 0x00C0:case 0x00C2:case 0x00C4:case 0x00E0:case 0x00E2:case 0x00E4:cp='A';break;
  case 0x00C7:case 0x00E7:cp='C';break;
  case 0x00C8:case 0x00C9:case 0x00CA:case 0x00CB:
  case 0x00E8:case 0x00E9:case 0x00EA:case 0x00EB:cp='E';break;
  case 0x00CE:case 0x00CF:case 0x00EE:case 0x00EF:cp='I';break;
  case 0x00D4:case 0x00D6:case 0x00F4:case 0x00F6:cp='O';break;
  case 0x00D9:case 0x00DB:case 0x00DC:case 0x00F9:case 0x00FB:case 0x00FC:cp='U';break;
  case 0x00FF:case 0x0178:cp='Y';break;
 }
 if(cp>='A'&&cp<='Z')return (int)(cp-'A');
 if(cp>='0'&&cp<='9')return 26+(int)(cp-'0');
 return -1;
}
static inline void kixui_line(unsigned char* p,unsigned int w,unsigned int h,int x0,int y0,int x1,int y1,
                       unsigned char r,unsigned char g,unsigned char b);
static inline void kixui_text(unsigned char* p,unsigned int w,unsigned int h,int x,int y,const char* s,unsigned char r,unsigned char g,unsigned char b){
 while(*s&&x<(int)w-4){
  const unsigned int cp=kixui_next_codepoint(&s);
  int id=kixui_glyph(cp);
  if(id>=0){
   for(unsigned int row=0;row<5u;++row)for(unsigned int col=0;col<3u;++col)
    if(kixui_font[id][row]&(1u<<(2u-col)))kixui_pixel(p,w,h,x+(int)col,y+(int)row,r,g,b);
  }else if(cp=='+'){
   kixui_pixel(p,w,h,x+1,y,r,g,b);kixui_pixel(p,w,h,x+1,y+2,r,g,b);
   kixui_pixel(p,w,h,x,y+1,r,g,b);kixui_pixel(p,w,h,x+2,y+1,r,g,b);
  }else if(cp=='-')kixui_rect(p,w,h,x,y+2,3,1,r,g,b);
  else if(cp=='*'){
   kixui_pixel(p,w,h,x+1,y,r,g,b);kixui_pixel(p,w,h,x,y+1,r,g,b);kixui_pixel(p,w,h,x+2,y+1,r,g,b);kixui_pixel(p,w,h,x+1,y+2,r,g,b);
  }else if(cp=='/')kixui_pixel(p,w,h,x+2,y,r,g,b),kixui_pixel(p,w,h,x+1,y+1,r,g,b),kixui_pixel(p,w,h,x,y+2,r,g,b);
  else if(cp=='.')kixui_pixel(p,w,h,x+1,y+4,r,g,b);
  else if(cp=='=')kixui_rect(p,w,h,x,y+1,3,1,r,g,b),kixui_rect(p,w,h,x,y+3,3,1,r,g,b);
  else if(cp==':')kixui_pixel(p,w,h,x+1,y+1,r,g,b),kixui_pixel(p,w,h,x+1,y+4,r,g,b);
  else if(cp=='(')kixui_pixel(p,w,h,x+2,y,r,g,b),kixui_pixel(p,w,h,x+1,y+1,r,g,b),kixui_pixel(p,w,h,x+1,y+2,r,g,b),kixui_pixel(p,w,h,x+2,y+3,r,g,b);
  else if(cp==')')kixui_pixel(p,w,h,x,y,r,g,b),kixui_pixel(p,w,h,x+1,y+1,r,g,b),kixui_pixel(p,w,h,x+1,y+2,r,g,b),kixui_pixel(p,w,h,x,y+3,r,g,b);
  else if(cp=='_')kixui_rect(p,w,h,x,y+4,3,1,r,g,b);
  if(cp==0x00E9u||cp==0x00C9u)
   kixui_line(p,w,h,x,y-1,x+2,y-2,r,g,b);
  else if(cp==0x00E8u||cp==0x00C8u||cp==0x00E0u||cp==0x00C0u||cp==0x00F9u||cp==0x00D9u)
   kixui_line(p,w,h,x,y-2,x+2,y-1,r,g,b);
  else if(cp==0x00E2u||cp==0x00C2u||cp==0x00EAu||cp==0x00CAu||
          cp==0x00EEu||cp==0x00CEu||cp==0x00F4u||cp==0x00D4u||
          cp==0x00FBu||cp==0x00DBu){
   kixui_pixel(p,w,h,x,y-1,r,g,b);kixui_pixel(p,w,h,x+1,y-2,r,g,b);kixui_pixel(p,w,h,x+2,y-1,r,g,b);
  }else if(cp==0x00E4u||cp==0x00C4u||cp==0x00EBu||cp==0x00CBu||
           cp==0x00EFu||cp==0x00CFu||cp==0x00F6u||cp==0x00D6u||
           cp==0x00FCu||cp==0x00DCu||cp==0x00FFu||cp==0x0178u){
   kixui_pixel(p,w,h,x,y-1,r,g,b);kixui_pixel(p,w,h,x+2,y-1,r,g,b);
  }else if(cp==0x00E7u||cp==0x00C7u)
   kixui_pixel(p,w,h,x+1,y+5,r,g,b);
  x+=4;
 }
}
static inline void kixui_number(unsigned char* p,unsigned int w,unsigned int h,int x,int y,
                         unsigned int value,unsigned char r,unsigned char g,unsigned char b){
 char digits[11];unsigned int n=0;do{digits[n++]=(char)('0'+value%10u);value/=10u;}while(value&&n<10u);
 while(n){char one[2]={digits[--n],0};kixui_text(p,w,h,x,y,one,r,g,b);x+=5;}
}
static inline void kixui_line(unsigned char* p,unsigned int w,unsigned int h,int x0,int y0,int x1,int y1,
                       unsigned char r,unsigned char g,unsigned char b){
 int dx=x1>x0?x1-x0:x0-x1,sx=x0<x1?1:-1;
 int dy=-(y1>y0?y1-y0:y0-y1),sy=y0<y1?1:-1,err=dx+dy;
 for(;;){kixui_pixel(p,w,h,x0,y0,r,g,b);if(x0==x1&&y0==y1)break;int e2=2*err;
  if(e2>=dy){err+=dy;x0+=sx;}if(e2<=dx){err+=dx;y0+=sy;}}
}
#endif
