#include "kix_program.h"
#include "kix_ui.h"
#define W 320u
#define H 240u
#define PW 15
#define PH 9
static unsigned char* frame;
static unsigned char board[16][10];
static unsigned int menu=0,score=0,lines=0,piece=0,rotation=0,tick=0;
static int px=7,py=4,gx=11,gy=4,game=0,done=0;
static const char* maze[PH]={"###############","#....#...#....#","#.##.#.#.#.##.#","#.............#","###.#.###.#.###","#...#.....#...#","#.#.###.###.#.#","#.............#","###############"};
static char map[PH][PW+1];
static const int shapes[7][4][2]={
 {{0,1},{1,1},{2,1},{3,1}},{{0,0},{1,0},{0,1},{1,1}},{{0,0},{1,0},{2,0},{1,1}},
 {{0,0},{0,1},{1,1},{2,1}},{{2,0},{0,1},{1,1},{2,1}},{{1,0},{2,0},{0,1},{1,1}},{{0,0},{1,0},{1,1},{2,1}}
};
static void block_pos(unsigned int p,unsigned int r,unsigned int n,int* x,int* y){
 int a=shapes[p][n][0],b=shapes[p][n][1];
 for(unsigned int i=0;i<r;++i){int t=a;a=-b;b=t;}
 int minx=0,miny=0;
 for(unsigned int i=0;i<4u;++i){int xx=shapes[p][i][0],yy=shapes[p][i][1];for(unsigned int j=0;j<r;++j){int t=xx;xx=-yy;yy=t;}if(xx<minx)minx=xx;if(yy<miny)miny=yy;}
 *x=a-minx;*y=b-miny;
}
static int hit(int x,int y,unsigned int p,unsigned int r){
 for(unsigned int i=0;i<4u;++i){int bx,by;block_pos(p,r,i,&bx,&by);bx+=x;by+=y;if(bx<0||bx>=10||by>=16)return 1;if(by>=0&&board[by][bx])return 1;}return 0;
}
static void spawn(void){piece=(piece+1u)%7u;rotation=0;px=3;py=0;if(hit(px,py,piece,rotation))game=3;}
static void lock_piece(void){
 for(unsigned int i=0;i<4u;++i){int x,y;block_pos(piece,rotation,i,&x,&y);x+=px;y+=py;if(y>=0&&y<16&&x>=0&&x<10)board[y][x]=(unsigned char)(piece+1u);}
 for(int y=15;y>=0;--y){int full=1;for(int x=0;x<10;++x)if(!board[y][x])full=0;if(full){for(int yy=y;yy>0;--yy)for(int x=0;x<10;++x)board[yy][x]=board[yy-1][x];for(int x=0;x<10;++x)board[0][x]=0;++lines;++score;++y;}}
 spawn();
}
static void draw_menu(void){
 kixui_rect(frame,W,H,0,0,W,H,7,16,28);kixui_rect(frame,W,H,0,0,W,22,15,55,78);kixui_text(frame,W,H,8,7,"KIX GAMES / RING 3",155,226,255);
 kixui_text(frame,W,H,8,48,"SELECT GAME WITH UP/DOWN",150,212,236);
 kixui_rect(frame,W,H,35,78,250,38,14,37,57);if(!menu)kixui_rect(frame,W,H,35,78,4,38,75,207,245);kixui_text(frame,W,H,53,94,"PAC-MAN",229,242,250);
 kixui_rect(frame,W,H,35,130,250,38,14,37,57);if(menu)kixui_rect(frame,W,H,35,130,4,38,75,207,245);kixui_text(frame,W,H,53,146,"TETRIS",229,242,250);
 kixui_text(frame,W,H,8,218,"ENTER START   ESC EXIT",130,203,226);
}
static void draw_pac(void){
 kixui_rect(frame,W,H,0,0,W,H,4,11,23);kixui_text(frame,W,H,8,7,"PAC-MAN",255,222,75);kixui_text(frame,W,H,190,7,"SCORE",150,210,232);kixui_number(frame,W,H,230,7,score,255,233,130);
 for(int y=0;y<PH;++y)for(int x=0;x<PW;++x){char t=map[y][x];int sx=40+x*16,sy=32+y*19;if(t=='#')kixui_rect(frame,W,H,sx,sy,14,16,23,70,145);else if(t=='.')kixui_rect(frame,W,H,sx+6,sy+7,3,3,245,219,145);}
 kixui_rect(frame,W,H,40+px*16+4,32+py*19+4,7,7,255,225,50);
 kixui_rect(frame,W,H,40+gx*16+4,32+gy*19+4,7,7,245,80,100);
 kixui_text(frame,W,H,8,222,"ARROWS MOVE   ESC MENU",135,204,228);
}
static void draw_tetris(void){
 kixui_rect(frame,W,H,0,0,W,H,6,13,24);kixui_text(frame,W,H,8,7,"TETRIS",155,226,255);kixui_text(frame,W,H,190,7,"LINES",140,210,235);kixui_number(frame,W,H,232,7,lines,255,231,145);
 for(int y=0;y<16;++y)for(int x=0;x<10;++x){int sx=70+x*12,sy=30+y*11;kixui_rect(frame,W,H,sx,sy,10,9,board[y][x]?50+board[y][x]*22:17,board[y][x]?95+board[y][x]*9:31,board[y][x]?130+board[y][x]*8:47);}
 if(game!=3)for(unsigned int i=0;i<4u;++i){int x,y;block_pos(piece,rotation,i,&x,&y);x+=px;y+=py;if(y>=0&&y<16)kixui_rect(frame,W,H,70+x*12,30+y*11,10,9,80,210,235);}
 if(game==3)kixui_text(frame,W,H,111,110,"GAME OVER",255,115,115);
 kixui_text(frame,W,H,8,222,"LEFT/RIGHT MOVE  UP ROTATE  DOWN DROP",126,201,225);
}
static void start_pac(void){for(int y=0;y<PH;++y)for(int x=0;x<PW;++x)map[y][x]=maze[y][x];px=1;py=1;gx=13;gy=7;score=0;game=1;}
static void start_tetris(void){for(int y=0;y<16;++y)for(int x=0;x<10;++x)board[y][x]=0;score=lines=0;game=2;spawn();}
static void pac_key(int key){
 int dx=0,dy=0;if(key==KIX_KEY_LEFT)dx=-1;else if(key==KIX_KEY_RIGHT)dx=1;else if(key==KIX_KEY_UP)dy=-1;else if(key==KIX_KEY_DOWN)dy=1;
 int nx=px+dx,ny=py+dy;if(nx>=0&&nx<PW&&ny>=0&&ny<PH&&map[ny][nx]!='#'){
  px=nx;py=ny;if(map[py][px]=='.'){map[py][px]=' ';++score;}
  if(gx<px)++gx;else if(gx>px)--gx;if(gy<py)++gy;else if(gy>py)--gy;if(px==gx&&py==gy)game=3;
 }
}
static void tetris_key(int key){
 if(key==KIX_KEY_LEFT&&!hit(px-1,py,piece,rotation))--px;
 else if(key==KIX_KEY_RIGHT&&!hit(px+1,py,piece,rotation))++px;
 else if(key==KIX_KEY_UP){unsigned int r=(rotation+1u)&3u;if(!hit(px,py,piece,r))rotation=r;}
 else if(key==KIX_KEY_DOWN){if(!hit(px,py+1,piece,rotation))++py;else lock_piece();}
}
void _start(const KixProgramAPI* api){
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||!api->gui_poll_key||!api->sleep||!api->get_ticks)return;
 frame=(unsigned char*)api->alloc(W*H*3u);if(!frame)return;
 unsigned int win=api->gui_open("KIX Games - Ring 3");if(!win){api->free(frame);return;}
 api->puts("KIXGAMES_RING3_READY\n");draw_menu();(void)api->gui_blit(win,frame,W,H);
 while(!done){
  int key=api->gui_poll_key(win);
  if(key==27){if(game){game=0;draw_menu();}else done=1;}
  else if(!game){if(key==KIX_KEY_UP||key==KIX_KEY_DOWN)menu^=1u;else if(key=='\n'){if(menu)start_tetris();else start_pac();}}
  else if(key=='m'||key=='M'){game=0;draw_menu();}
  else if(game==1)pac_key(key);
  else if(game==2&&game!=3)tetris_key(key);
  if(game==2&&game!=3){unsigned int now=api->get_ticks();if(now-tick>=28u){tick=now;if(!hit(px,py+1,piece,rotation))++py;else lock_piece();}}
  if(key>=0||game==2){if(game==0)draw_menu();else if(game==1)draw_pac();else draw_tetris();(void)api->gui_blit(win,frame,W,H);}
  api->sleep(2u);
 }
 (void)api->gui_close(win);api->free(frame);api->puts("KIXGAMES_RING3_DONE\n");
}