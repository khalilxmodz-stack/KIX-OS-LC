#include "kix_program.h"

#define WIDTH 160
#define HEIGHT 144
#define PIXELS (WIDTH * HEIGHT)
#define RGB_BYTES (PIXELS * 3)

static const int sin_q15[64] = {
    0,3212,6393,9512,12539,15446,18204,20787,
    23170,25329,27245,28898,30274,31356,32137,32610,
    32767,32610,32137,31356,30274,28898,27245,25329,
    23170,20787,18204,15446,12539,9512,6393,3212,
    0,-3212,-6393,-9512,-12539,-15446,-18204,-20787,
    -23170,-25329,-27245,-28898,-30274,-31356,-32137,-32610,
    -32767,-32610,-32137,-31356,-30274,-28898,-27245,-25329,
    -23170,-20787,-18204,-15446,-12539,-9512,-6393,-3212
};
static const int vertices[8][3] = {
    {-34,-34,-34},{34,-34,-34},{34,34,-34},{-34,34,-34},
    {-34,-34,34},{34,-34,34},{34,34,34},{-34,34,34}
};
static const unsigned char faces[6][4] = {
    {4,5,6,7},{1,0,3,2},{5,1,2,6},
    {0,4,7,3},{7,6,2,3},{0,1,5,4}
};
static const unsigned char face_rgb[6][3] = {
    {48,190,238},{35,108,205},{62,222,192},
    {40,145,170},{115,145,255},{27,75,125}
};
typedef struct Vertex2D { int x,y,z; } Vertex2D;

static int qmul(int value,int q15){return (value*q15)/32768;}
static int wrap64(int value){return value&63;}
static int min_int(int a,int b){return a<b?a:b;}
static int max_int(int a,int b){return a>b?a:b;}
static int edge(int ax,int ay,int bx,int by,int px,int py){
    return (px-ax)*(by-ay)-(py-ay)*(bx-ax);
}
static void put_pixel(unsigned char* pixels,int x,int y,
                      unsigned char r,unsigned char g,unsigned char b){
    unsigned int offset;
    if(x<0||x>=WIDTH||y<0||y>=HEIGHT)return;
    offset=((unsigned int)y*WIDTH+(unsigned int)x)*3u;
    pixels[offset]=r;pixels[offset+1u]=g;pixels[offset+2u]=b;
}
static void clear_scene(unsigned char* pixels){
    int x,y;
    for(y=0;y<HEIGHT;++y){
        for(x=0;x<WIDTH;++x){
            unsigned int o=((unsigned int)y*WIDTH+(unsigned int)x)*3u;
            pixels[o]=(unsigned char)(3u+(unsigned int)y/18u);
            pixels[o+1u]=(unsigned char)(10u+(unsigned int)y/11u);
            pixels[o+2u]=(unsigned char)(25u+(unsigned int)y/5u);
        }
    }
    for(x=0;x<WIDTH;x+=16)for(y=0;y<HEIGHT;y+=16)
        put_pixel(pixels,x,y,17,39,62);
}
static void draw_triangle(unsigned char* pixels,int* depth,
                          const Vertex2D* a,const Vertex2D* b,const Vertex2D* c,
                          unsigned char r,unsigned char g,unsigned char blue){
    int area=edge(a->x,a->y,b->x,b->y,c->x,c->y);
    int sign=area<0?-1:1;
    int left=min_int(a->x,min_int(b->x,c->x));
    int right=max_int(a->x,max_int(b->x,c->x));
    int top=min_int(a->y,min_int(b->y,c->y));
    int bottom=max_int(a->y,max_int(b->y,c->y));
    int x,y;
    if(!area)return;
    if(area<0)area=-area;
    if(left<0)left=0;
    if(top<0)top=0;
    if(right>=WIDTH)right=WIDTH-1;
    if(bottom>=HEIGHT)bottom=HEIGHT-1;
    if(left>right||top>bottom)return;
    for(y=top;y<=bottom;++y){
        for(x=left;x<=right;++x){
            int w0=edge(b->x,b->y,c->x,c->y,x,y)*sign;
            int w1=edge(c->x,c->y,a->x,a->y,x,y)*sign;
            int w2=edge(a->x,a->y,b->x,b->y,x,y)*sign;
            int z,index;
            if(w0<0||w1<0||w2<0)continue;
            z=(w0*a->z+w1*b->z+w2*c->z)/area;
            index=y*WIDTH+x;
            if(z<depth[index]){
                unsigned int shade=(unsigned int)(170-(z>150?50:z/5));
                depth[index]=z;
                put_pixel(pixels,x,y,
                    (unsigned char)((unsigned int)r*shade/170u),
                    (unsigned char)((unsigned int)g*shade/170u),
                    (unsigned char)((unsigned int)blue*shade/170u));
            }
        }
    }
}
static void draw_visible_edge(unsigned char* pixels,const int* depth,
                              const Vertex2D* a,const Vertex2D* b){
    int dx=b->x-a->x,dy=b->y-a->y;
    int steps=max_int(dx<0?-dx:dx,dy<0?-dy:dy);
    int i;
    if(!steps)steps=1;
    for(i=0;i<=steps;++i){
        int x=a->x+(dx*i)/steps,y=a->y+(dy*i)/steps;
        int z=a->z+((b->z-a->z)*i)/steps;
        if(x>=0&&x<WIDTH&&y>=0&&y<HEIGHT&&z<=depth[y*WIDTH+x]+2)
            put_pixel(pixels,x,y,205,245,255);
    }
}
static void render_cube(unsigned char* pixels,int* depth,unsigned int frame,int rotate_x,int rotate_y,int zoom){
    Vertex2D projected[8];
    int ax=(int)frame+rotate_x,ay=(int)(frame*2u+9u)+rotate_y,az=(int)(frame+23u);
    int sx=sin_q15[wrap64(ax)],cx=sin_q15[wrap64(ax+16)];
    int sy=sin_q15[wrap64(ay)],cy=sin_q15[wrap64(ay+16)];
    int sz=sin_q15[wrap64(az)],cz=sin_q15[wrap64(az+16)];
    unsigned int i,f;
    clear_scene(pixels);
    for(i=0;i<PIXELS;++i)depth[i]=0x7FFFFFFF;
    for(i=0;i<8u;++i){
        int x=vertices[i][0],y=vertices[i][1],z=vertices[i][2];
        int y1=qmul(y,cx)-qmul(z,sx);
        int z1=qmul(y,sx)+qmul(z,cx);
        int x2=qmul(x,cy)+qmul(z1,sy);
        int z2=-qmul(x,sy)+qmul(z1,cy);
        int x3=qmul(x2,cz)-qmul(y1,sz);
        int y3=qmul(x2,sz)+qmul(y1,cz);
        int camera_z=z2+142;
        if(camera_z<30)camera_z=30;
        projected[i].x=80+(x3*zoom)/camera_z;
        projected[i].y=72-(y3*zoom)/camera_z;
        projected[i].z=camera_z;
    }
    for(f=0;f<6u;++f){
        const unsigned char* q=faces[f];
        const unsigned char* color=face_rgb[f];
        draw_triangle(pixels,depth,&projected[q[0]],&projected[q[1]],&projected[q[2]],
            color[0],color[1],color[2]);
        draw_triangle(pixels,depth,&projected[q[0]],&projected[q[2]],&projected[q[3]],
            color[0],color[1],color[2]);
    }
    for(f=0;f<6u;++f){
        const unsigned char* q=faces[f];
        draw_visible_edge(pixels,depth,&projected[q[0]],&projected[q[1]]);
        draw_visible_edge(pixels,depth,&projected[q[1]],&projected[q[2]]);
        draw_visible_edge(pixels,depth,&projected[q[2]],&projected[q[3]]);
        draw_visible_edge(pixels,depth,&projected[q[3]],&projected[q[0]]);
    }
}
void _start(const KixProgramAPI* api){
    unsigned char* pixels;
    int* depth;
    unsigned int window,frame=0;
    int rotate_x=0,rotate_y=0,zoom=100,auto_rotate=1,presented=0;
    if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||
       !api->gui_poll_key||!api->sleep)return;
    pixels=(unsigned char*)api->alloc(RGB_BYTES);
    depth=(int*)api->alloc(PIXELS*(unsigned int)sizeof(int));
    if(!pixels||!depth){
        api->puts("KIX3D: software 3D surface allocation failed.\\n");
        if(pixels)api->free(pixels);
        if(depth)api->free(depth);
        return;
    }
    window=api->gui_open("KIX 3D LAB - SOFTWARE 3D");
    if(!window){
        api->puts("KIX3D: Ring 3 graphics window unavailable.\\n");
        api->free(depth);api->free(pixels);return;
    }
    for(;;){
        int key;
        while((key=api->gui_poll_key(window))!=-1){
            if(key==27){
                (void)api->gui_close(window);
                api->puts("KIX3D_DONE\\n");
                api->free(depth);api->free(pixels);
                return;
            }
            if(key==KIX_KEY_LEFT) rotate_y-=2;
            else if(key==KIX_KEY_RIGHT) rotate_y+=2;
            else if(key==KIX_KEY_UP) rotate_x-=2;
            else if(key==KIX_KEY_DOWN) rotate_x+=2;
            else if(key=='+'||key=='=') {if(zoom<150)zoom+=5;}
            else if(key=='-') {if(zoom>55)zoom-=5;}
            else if(key==' ') auto_rotate=!auto_rotate;
            else if(key=='r'||key=='R'){rotate_x=0;rotate_y=0;zoom=100;auto_rotate=1;}
        }
        render_cube(pixels,depth,frame,rotate_x,rotate_y,zoom);
        if(api->gui_blit(window,pixels,WIDTH,HEIGHT)!=0)break;
        if(!presented){
            api->puts("KIX3D_FRAME_PASS\\n");
            api->puts("KIX3D_SOLID_PIPELINE_PASS\\n");
            presented=1;
        }
        if(auto_rotate)++frame;
        api->sleep(1u);
    }
    (void)api->gui_close(window);
    api->puts("KIX3D_DONE\\n");
    api->free(depth);
    api->free(pixels);
}
