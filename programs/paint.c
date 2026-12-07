#include "kix_program.h"
#include "kix_ui.h"
#define W 320u
#define H 240u
#define CW 128u
#define CH 80u
#define CP (CW*CH)
#define RAW_BYTES (CH*(1u+CW*3u))
#define PNG_BYTES 33000u
static unsigned char* frame;
static unsigned char canvas[CP*3u],undo_canvas[CP*3u],png[RAW_BYTES+96u],zdata[RAW_BYTES+16u];
static unsigned short flood_queue[CP];
static const unsigned char colors[8][3]={{15,20,30},{255,255,255},{40,170,245},{40,210,150},{245,190,55},{235,80,100},{180,120,245},{35,35,40}};
static unsigned int color_index=2,tool=0,brush_size=2;
static int drawing=0,dirty=1,undo_valid=0,changed=0;
static int start_x=0,start_y=0,last_x=0,last_y=0;
static unsigned int previous_buttons=0;
static const char* tool_names[6]={"BRUSH","ERASER","LINE","RECT","FILL","CIRCLE"};
static unsigned int be32(unsigned char* p,unsigned int v){p[0]=(unsigned char)(v>>24);p[1]=(unsigned char)(v>>16);p[2]=(unsigned char)(v>>8);p[3]=(unsigned char)v;return 4u;}
static unsigned int crc32_bytes(const unsigned char* p,unsigned int n){
 unsigned int c=0xFFFFFFFFu;for(unsigned int i=0;i<n;++i){c^=p[i];for(unsigned int b=0;b<8u;++b)c=(c>>1)^((c&1u)?0xEDB88320u:0u);}return c^0xFFFFFFFFu;
}
static void chunk(unsigned int* at,const char* type,const unsigned char* data,unsigned int n){
 unsigned int start=*at;be32(png+*at,n);*at+=4u;
 for(unsigned int i=0;i<4u;++i)png[(*at)++]=(unsigned char)type[i];
 for(unsigned int i=0;i<n;++i)png[(*at)++]=data[i];
 be32(png+*at,crc32_bytes(png+start+4u,n+4u));*at+=4u;
}
static int save_png(const KixProgramAPI* api){
 unsigned int z=0,a=1u,b=0u;zdata[z++]=0x78u;zdata[z++]=0x01u;
 const unsigned int n=RAW_BYTES;zdata[z++]=1u;zdata[z++]=(unsigned char)n;zdata[z++]=(unsigned char)(n>>8);
 const unsigned int inv=(~n)&0xFFFFu;zdata[z++]=(unsigned char)inv;zdata[z++]=(unsigned char)(inv>>8);
 for(unsigned int y=0;y<CH;++y){unsigned char filter=0u;zdata[z++]=filter;a=(a+filter)%65521u;b=(b+a)%65521u;
  for(unsigned int x=0;x<CW*3u;++x){unsigned char value=canvas[y*CW*3u+x];zdata[z++]=value;a=(a+value)%65521u;b=(b+a)%65521u;}}
 be32(zdata+z,(b<<16)|a);z+=4u;
 unsigned int out=0;const unsigned char sig[8]={137,80,78,71,13,10,26,10};for(unsigned int i=0;i<8u;++i)png[out++]=sig[i];
 unsigned char ihdr[13];be32(ihdr,CW);be32(ihdr+4u,CH);ihdr[8]=8u;ihdr[9]=2u;ihdr[10]=ihdr[11]=ihdr[12]=0u;
 chunk(&out,"IHDR",ihdr,13u);chunk(&out,"IDAT",zdata,z);chunk(&out,"IEND",0,0u);
 return out<=sizeof(png)&&api->file_write("PAINT.PNG",png,out)==0;
}
static void snapshot(void){for(unsigned int i=0;i<sizeof(canvas);++i)undo_canvas[i]=canvas[i];undo_valid=1;}
static void put_canvas(int x,int y,unsigned int c){
 if(x<0||y<0||x>=(int)CW||y>=(int)CH)return;
 unsigned int at=((unsigned int)y*CW+(unsigned int)x)*3u;
 canvas[at]=colors[c][0];canvas[at+1u]=colors[c][1];canvas[at+2u]=colors[c][2];changed=1;
}
static void line_canvas(int x0,int y0,int x1,int y1,unsigned int c){
 int dx=x1>x0?x1-x0:x0-x1,sx=x0<x1?1:-1,dy=-(y1>y0?y1-y0:y0-y1),sy=y0<y1?1:-1,err=dx+dy;
 for(;;){int radius=(int)(brush_size/2u);for(int by=-radius;by<=radius;++by)for(int bx=-radius;bx<=radius;++bx)put_canvas(x0+bx,y0+by,c);if(x0==x1&&y0==y1)break;int e2=2*err;if(e2>=dy){err+=dy;x0+=sx;}if(e2<=dx){err+=dx;y0+=sy;}}
}
static void rect_canvas(int x0,int y0,int x1,int y1,unsigned int c){
 line_canvas(x0,y0,x1,y0,c);line_canvas(x1,y0,x1,y1,c);line_canvas(x1,y1,x0,y1,c);line_canvas(x0,y1,x0,y0,c);
}
static void flood_push(unsigned int index,unsigned char tr,unsigned char tg,unsigned char tb,unsigned char rr,unsigned char rg,unsigned char rb,unsigned int* tail){unsigned int at=index*3u;if(canvas[at]==tr&&canvas[at+1u]==tg&&canvas[at+2u]==tb){canvas[at]=rr;canvas[at+1u]=rg;canvas[at+2u]=rb;flood_queue[(*tail)++]=(unsigned short)index;}}
static void flood(int x,int y){unsigned int start=(unsigned int)y*CW+(unsigned int)x,off=start*3u;unsigned char tr=canvas[off],tg=canvas[off+1u],tb=canvas[off+2u],rr=colors[color_index][0],rg=colors[color_index][1],rb=colors[color_index][2];if(tr==rr&&tg==rg&&tb==rb)return;unsigned int head=0,tail=0;canvas[off]=rr;canvas[off+1u]=rg;canvas[off+2u]=rb;flood_queue[tail++]=(unsigned short)start;while(head<tail){unsigned int at=flood_queue[head++],px=at%CW,py=at/CW;if(px)flood_push(at-1u,tr,tg,tb,rr,rg,rb,&tail);if(px+1u<CW)flood_push(at+1u,tr,tg,tb,rr,rg,rb,&tail);if(py)flood_push(at-CW,tr,tg,tb,rr,rg,rb,&tail);if(py+1u<CH)flood_push(at+CW,tr,tg,tb,rr,rg,rb,&tail);}dirty=1;}

static void circle_canvas(int cx,int cy,int ex,int ey,unsigned int c){int dx=ex-cx,dy=ey-cy;int radius=dx<0?-dx:dx;if((dy<0?-dy:dy)>radius)radius=dy<0?-dy:dy;int x=radius,y=0,error=0;while(x>=y){put_canvas(cx+x,cy+y,c);put_canvas(cx+y,cy+x,c);put_canvas(cx-y,cy+x,c);put_canvas(cx-x,cy+y,c);put_canvas(cx-x,cy-y,c);put_canvas(cx-y,cy-x,c);put_canvas(cx+y,cy-x,c);put_canvas(cx+x,cy-y,c);++y;if(error<=0)error+=2*y+1;if(error>0){--x;error-=2*x+1;}}}
static void render(void){
 kixui_rect(frame,W,H,0,0,W,H,7,17,29);kixui_rect(frame,W,H,0,0,W,17,15,54,78);
 kixui_text(frame,W,H,7,6,"KIX PAINT STUDIO RING 3",155,226,255);
 for(unsigned int i=0;i<8u;++i){int x=8+(int)i*27;kixui_rect(frame,W,H,x,22,22,11,colors[i][0],colors[i][1],colors[i][2]);if(i==color_index)kixui_rect(frame,W,H,x-2,20,26,2,85,218,255);}
 static const char* names[8]={"B","E","L","R","F","O","U","S"};
 for(unsigned int i=0;i<8u;++i){int x=8+(int)i*38;kixui_rect(frame,W,H,x,39,34,15,22,55,78);if(i==tool)kixui_rect(frame,W,H,x,39,3,15,89,222,255);kixui_text(frame,W,H,x+14,44,names[i],226,241,250);}
 kixui_rect(frame,W,H,29,58,262,164,196,209,220);
 for(unsigned int y=0;y<CH;++y)for(unsigned int x=0;x<CW;++x){unsigned int at=(y*CW+x)*3u,dy=61u+y*2u,dx=32u+x*2u;unsigned char r=canvas[at],g=canvas[at+1u],b=canvas[at+2u];for(unsigned int yy=0;yy<2u;++yy)for(unsigned int xx=0;xx<2u;++xx){unsigned int out=((dy+yy)*W+dx+xx)*3u;frame[out]=r;frame[out+1u]=g;frame[out+2u]=b;}}
 kixui_rect(frame,W,H,0,225,W,15,14,37,55);
 kixui_text(frame,W,H,7,230,"TOOL",132,185,210);kixui_text(frame,W,H,34,230,tool_names[tool],130,228,178);
 kixui_text(frame,W,H,125,230,"SIZE +/-  SAVE S  UNDO U",157,199,221);
}
static void click_tool(const KixProgramAPI* api,unsigned int x,unsigned int y){
 if(y>=22u&&y<36u&&x>=8u&&x<224u){unsigned int i=(x-8u)/27u;if(i<8u){color_index=i;dirty=1;}return;}
 if(y>=39u&&y<55u&&x>=8u&&x<312u){unsigned int i=(x-8u)/38u;if(i<6u)tool=i;else if(i==6u){if(undo_valid){for(unsigned int n=0;n<sizeof(canvas);++n)canvas[n]=undo_canvas[n];undo_valid=0;dirty=1;}}else if(i==7u){if(save_png(api))api->puts("KIXPAINT_PNG_SAVE_PASS\n");else api->puts("KIXPAINT_SAVE_FAIL\n");}dirty=1;
 }
}
void _start(const KixProgramAPI* api){
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||!api->gui_poll_key||!api->gui_poll_mouse||!api->file_write||!api->sleep)return;
 frame=(unsigned char*)api->alloc(W*H*3u);if(!frame)return;
 unsigned int win=api->gui_open("KIX Paint Studio - Ring 3");if(!win){api->free(frame);return;}
 for(unsigned int i=0;i<CP;++i){canvas[i*3u]=255u;canvas[i*3u+1u]=255u;canvas[i*3u+2u]=255u;}
 api->puts("KIXPAINT_RING3_READY\n");int done=0,first=1;unsigned int x=0,y=0,b=0;
 while(!done){
  int key;while((key=api->gui_poll_key(win))!=-1){
   if(key==27){done=1;break;}
   if(key=='s'||key=='S'){if(save_png(api))api->puts("KIXPAINT_PNG_SAVE_PASS\n");else api->puts("KIXPAINT_SAVE_FAIL\n");}
   else if(key=='u'||key=='U'){if(undo_valid){for(unsigned int n=0;n<sizeof(canvas);++n)canvas[n]=undo_canvas[n];undo_valid=0;dirty=1;}}
   else if(key=='+'||key=='='){if(brush_size<8u)++brush_size;dirty=1;}else if(key=='-'){if(brush_size>1u)--brush_size;dirty=1;}
   else if(key=='b'||key=='B')tool=0;else if(key=='e'||key=='E')tool=1;else if(key=='l'||key=='L')tool=2;else if(key=='r'||key=='R')tool=3;else if(key=='f'||key=='F')tool=4;else if(key=='o'||key=='O')tool=5;
   dirty=1;
  }
  if(done)break;
  if(api->gui_poll_mouse(win,&x,&y,&b)==0){
   int left=(b&1u)!=0,was=(previous_buttons&1u)!=0;
   if(left&&!was){
    if(y<55u)click_tool(api,x,y);
    else if(x>=32u&&x<288u&&y>=61u&&y<221u){
     int px=(int)((x-32u)/2u),py=(int)((y-61u)/2u);snapshot();start_x=last_x=px;start_y=last_y=py;drawing=1;
     if(tool==4u){flood(px,py);drawing=0;}
     else if(tool<2u)line_canvas(px,py,px,py,tool==1u?1u:color_index);
    }
   }else if(left&&was&&drawing&&x>=32u&&x<288u&&y>=61u&&y<221u){
    int px=(int)((x-32u)/2u),py=(int)((y-61u)/2u);
    if(tool<2u)line_canvas(last_x,last_y,px,py,tool==1u?1u:color_index);
    else{
     for(unsigned int n=0;n<sizeof(canvas);++n)canvas[n]=undo_canvas[n];
     if(tool==2u)line_canvas(start_x,start_y,px,py,color_index);
     else if(tool==3u)rect_canvas(start_x,start_y,px,py,color_index);
     else if(tool==5u)circle_canvas(start_x,start_y,px,py,color_index);
    }
    last_x=px;last_y=py;dirty=1;
   }
   if(!left&&was)drawing=0;
   previous_buttons=b;
  }
  if(changed){dirty=1;changed=0;}
  if(dirty||first){render();if(api->gui_blit(win,frame,W,H)!=0)break;dirty=0;first=0;api->puts("KIXPAINT_FRAME_PASS\n");}
  api->sleep(1u);
 }
 (void)api->gui_close(win);api->puts("KIXPAINT_DONE\n");api->free(frame);
}
