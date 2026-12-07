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
static void kixui_pixel(unsigned char* p,unsigned int w,unsigned int h,int x,int y,
                        unsigned char r,unsigned char g,unsigned char b){
 if(x<0||y<0||(unsigned int)x>=w||(unsigned int)y>=h)return;
 unsigned int at=((unsigned int)y*w+(unsigned int)x)*3u;p[at]=r;p[at+1u]=g;p[at+2u]=b;
}
static void kixui_rect(unsigned char* p,unsigned int w,unsigned int h,int x,int y,int rw,int rh,
                       unsigned char r,unsigned char g,unsigned char b){
 if(rw<=0||rh<=0)return;
 for(int yy=y;yy<y+rh;++yy)for(int xx=x;xx<x+rw;++xx)kixui_pixel(p,w,h,xx,yy,r,g,b);
}
static int kixui_glyph(char c){
 if(c>='a'&&c<='z')c=(char)(c-'a'+'A');
 if(c>='A'&&c<='Z')return c-'A';
 if(c>='0'&&c<='9')return 26+c-'0';
 return -1;
}
static void kixui_text(unsigned char* p,unsigned int w,unsigned int h,int x,int y,const char* s,
                       unsigned char r,unsigned char g,unsigned char b){
 while(*s&&x<(int)w-4){
  int id=kixui_glyph(*s);
  if(id>=0)for(unsigned int row=0;row<5u;++row)for(unsigned int col=0;col<3u;++col)
   if(kixui_font[id][row]&(1u<<(2u-col)))kixui_pixel(p,w,h,x+(int)col,y+(int)row,r,g,b);
  else if(*s=='+'){kixui_pixel(p,w,h,x+1,y,r,g,b);kixui_pixel(p,w,h,x+1,y+2,r,g,b);kixui_pixel(p,w,h,x,y+1,r,g,b);kixui_pixel(p,w,h,x+2,y+1,r,g,b);}
  else if(*s=='-')kixui_rect(p,w,h,x,y+2,3,1,r,g,b);
  else if(*s=='*'){kixui_pixel(p,w,h,x+1,y,r,g,b);kixui_pixel(p,w,h,x,y+1,r,g,b);kixui_pixel(p,w,h,x+2,y+1,r,g,b);kixui_pixel(p,w,h,x+1,y+2,r,g,b);}
  else if(*s=='/')kixui_pixel(p,w,h,x+2,y,r,g,b),kixui_pixel(p,w,h,x+1,y+1,r,g,b),kixui_pixel(p,w,h,x,y+2,r,g,b);
  else if(*s=='.')kixui_pixel(p,w,h,x+1,y+4,r,g,b);
  else if(*s=='=')kixui_rect(p,w,h,x,y+1,3,1,r,g,b),kixui_rect(p,w,h,x,y+3,3,1,r,g,b);
  else if(*s==':')kixui_pixel(p,w,h,x+1,y+1,r,g,b),kixui_pixel(p,w,h,x+1,y+4,r,g,b);
  else if(*s=='(')kixui_pixel(p,w,h,x+2,y,r,g,b),kixui_pixel(p,w,h,x+1,y+1,r,g,b),kixui_pixel(p,w,h,x+1,y+2,r,g,b),kixui_pixel(p,w,h,x+2,y+3,r,g,b);
  else if(*s==')')kixui_pixel(p,w,h,x,y,r,g,b),kixui_pixel(p,w,h,x+1,y+1,r,g,b),kixui_pixel(p,w,h,x+1,y+2,r,g,b),kixui_pixel(p,w,h,x,y+3,r,g,b);
  else if(*s=='_')kixui_rect(p,w,h,x,y+4,3,1,r,g,b);
  x+=4;++s;
 }
}
static void kixui_number(unsigned char* p,unsigned int w,unsigned int h,int x,int y,
                         unsigned int value,unsigned char r,unsigned char g,unsigned char b){
 char digits[11];unsigned int n=0;do{digits[n++]=(char)('0'+value%10u);value/=10u;}while(value&&n<10u);
 while(n){char c=digits[--n];kixui_text(p,w,h,x,y,&c,r,g,b);x+=5;}
}
static void kixui_line(unsigned char* p,unsigned int w,unsigned int h,int x0,int y0,int x1,int y1,
                       unsigned char r,unsigned char g,unsigned char b){
 int dx=x1>x0?x1-x0:x0-x1,sx=x0<x1?1:-1;
 int dy=-(y1>y0?y1-y0:y0-y1),sy=y0<y1?1:-1,err=dx+dy;
 for(;;){kixui_pixel(p,w,h,x0,y0,r,g,b);if(x0==x1&&y0==y1)break;int e2=2*err;
  if(e2>=dy){err+=dy;x0+=sx;}if(e2<=dx){err+=dx;y0+=sy;}}
}
#endif
