#include "kix_program.h"

#define VIEW_W 160
#define VIEW_H 144
#define PIXELS (VIEW_W * VIEW_H)
#define RGB_BYTES (PIXELS * 3)
#define MAX_VERTICES 8
#define MAX_EDGES 12

typedef struct Mesh {
    int vertex[MAX_VERTICES][3];
    unsigned char edge[MAX_EDGES][2];
    unsigned int vertex_count, edge_count, kind, selected, axis;
} Mesh;
typedef struct ScreenVertex { int x, y, z; } ScreenVertex;

static const int sine[64] = {
    0,3212,6393,9512,12539,15446,18204,20787,
    23170,25329,27245,28898,30274,31356,32137,32610,
    32767,32610,32137,31356,30274,28898,27245,25329,
    23170,20787,18204,15446,12539,9512,6393,3212,
    0,-3212,-6393,-9512,-12539,-15446,-18204,-20787,
    -23170,-25329,-27245,-28898,-30274,-31356,-32137,-32610,
    -32767,-32610,-32137,-31356,-30274,-28898,-27245,-25329,
    -23170,-20787,-18204,-15446,-12539,-9512,-6393,-3212
};
static const unsigned char font[36][5] = {
    {2,5,7,5,5},{6,5,6,5,6},{3,4,4,4,3},{6,5,5,5,6},
    {7,4,6,4,7},{7,4,6,4,4},{3,4,5,5,3},{5,5,7,5,5},
    {7,2,2,2,7},{1,1,1,5,2},{5,5,6,5,5},{4,4,4,4,7},
    {5,7,7,5,5},{5,7,7,7,5},{2,5,5,5,2},{6,5,6,4,4},
    {2,5,5,7,3},{6,5,6,5,5},{3,4,2,1,6},{7,2,2,2,2},
    {5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},
    {5,5,2,2,2},{7,1,2,4,7},
    {7,5,5,5,7},{2,6,2,2,7},{6,1,2,4,7},{6,1,2,1,6},
    {5,5,7,1,1},{7,4,6,1,6},{3,4,7,5,7},{7,1,2,2,2},
    {7,5,7,5,7},{7,5,7,1,6}
};

static Mesh mesh;
static int angle_x, angle_y, angle_z, zoom, auto_rotate, show_wire;

static int qmul(int value,int scale) { return value * scale / 32768; }
static int wrap_angle(int value) { return value & 63; }
static int absolute(int value) { return value < 0 ? -value : value; }
static void put_pixel(unsigned char* p,int x,int y,unsigned char r,unsigned char g,unsigned char b) {
    unsigned int at;
    if(x<0||x>=VIEW_W||y<0||y>=VIEW_H)return;
    at=((unsigned int)y*VIEW_W+(unsigned int)x)*3u;
    p[at]=r;p[at+1u]=g;p[at+2u]=b;
}
static void fill_rect(unsigned char* p,int x,int y,int w,int h,unsigned char r,unsigned char g,unsigned char b) {
    int xx,yy;
    for(yy=y;yy<y+h;++yy)for(xx=x;xx<x+w;++xx)put_pixel(p,xx,yy,r,g,b);
}
static int glyph(char c) {
    if(c>='A'&&c<='Z')return c-'A';
    if(c>='0'&&c<='9')return 26+c-'0';
    return -1;
}
static void draw_text(unsigned char* p,int x,int y,const char* s,
                      unsigned char r,unsigned char g,unsigned char b) {
    while(*s&&x<VIEW_W-4) {
        const int id=glyph(*s);
        unsigned int row,col;
        if(id>=0) {
            for(row=0;row<5u;++row)for(col=0;col<3u;++col) {
                if(font[id][row]&(1u<<(2u-col)))put_pixel(p,x+(int)col,y+(int)row,r,g,b);
            }
        } else if(*s=='+') {
            put_pixel(p,x+1,y,r,g,b);put_pixel(p,x+1,y+2,r,g,b);
            put_pixel(p,x,y+1,r,g,b);put_pixel(p,x+2,y+1,r,g,b);
        }
        x+=4;++s;
    }
}
static void draw_number(unsigned char* p,int x,int y,unsigned int value,
                        unsigned char r,unsigned char g,unsigned char b) {
    char digits[10];unsigned int n=0;
    do{digits[n++]=(char)('0'+value%10u);value/=10u;}while(value&&n<sizeof(digits));
    while(n) {
        const int id=glyph(digits[--n]);unsigned int row,col;
        for(row=0;row<5u;++row)for(col=0;col<3u;++col) {
            if(font[id][row]&(1u<<(2u-col)))put_pixel(p,x+(int)col,y+(int)row,r,g,b);
        }
        x+=4;
    }
}
static void add_edge(unsigned int a,unsigned int b) {
    if(mesh.edge_count>=MAX_EDGES)return;
    mesh.edge[mesh.edge_count][0]=(unsigned char)a;
    mesh.edge[mesh.edge_count][1]=(unsigned char)b;
    ++mesh.edge_count;
}
static void set_vertex(unsigned int n,int x,int y,int z) {
    mesh.vertex[n][0]=x;mesh.vertex[n][1]=y;mesh.vertex[n][2]=z;
}
static void create_mesh(unsigned int kind) {
    mesh.kind=kind;mesh.selected=0;mesh.axis=0;mesh.edge_count=0;
    if(kind==0u) {
        mesh.vertex_count=8u;
        set_vertex(0,-32,-32,-32);set_vertex(1,32,-32,-32);
        set_vertex(2,32,32,-32);set_vertex(3,-32,32,-32);
        set_vertex(4,-32,-32,32);set_vertex(5,32,-32,32);
        set_vertex(6,32,32,32);set_vertex(7,-32,32,32);
        add_edge(0,1);add_edge(1,2);add_edge(2,3);add_edge(3,0);
        add_edge(4,5);add_edge(5,6);add_edge(6,7);add_edge(7,4);
        add_edge(0,4);add_edge(1,5);add_edge(2,6);add_edge(3,7);
    } else if(kind==1u) {
        mesh.vertex_count=5u;
        set_vertex(0,-38,-28,-32);set_vertex(1,38,-28,-32);
        set_vertex(2,38,-28,32);set_vertex(3,-38,-28,32);set_vertex(4,0,42,0);
        add_edge(0,1);add_edge(1,2);add_edge(2,3);add_edge(3,0);
        add_edge(0,4);add_edge(1,4);add_edge(2,4);add_edge(3,4);
    } else {
        mesh.vertex_count=6u;
        set_vertex(0,0,42,0);set_vertex(1,0,-42,0);
        set_vertex(2,-38,0,0);set_vertex(3,0,0,-38);
        set_vertex(4,38,0,0);set_vertex(5,0,0,38);
        add_edge(0,2);add_edge(0,3);add_edge(0,4);add_edge(0,5);
        add_edge(1,2);add_edge(1,3);add_edge(1,4);add_edge(1,5);
        add_edge(2,3);add_edge(3,4);add_edge(4,5);add_edge(5,2);
    }
}
static void reset_view(void) {
    angle_x=0;angle_y=0;angle_z=0;zoom=110;auto_rotate=0;show_wire=1;
}
static void draw_line(unsigned char* p,int x0,int y0,int x1,int y1,
                      unsigned char r,unsigned char g,unsigned char b) {
    int dx=absolute(x1-x0),sx=x0<x1?1:-1;
    int dy=-absolute(y1-y0),sy=y0<y1?1:-1;
    int error=dx+dy;
    for(;;) {
        put_pixel(p,x0,y0,r,g,b);
        if(x0==x1&&y0==y1)break;
        {
            const int twice=2*error;
            if(twice>=dy){error+=dy;x0+=sx;}
            if(twice<=dx){error+=dx;y0+=sy;}
        }
    }
}
static void render(unsigned char* p) {
    ScreenVertex projected[MAX_VERTICES];
    const int sx=sine[wrap_angle(angle_x)],cx=sine[wrap_angle(angle_x+16)];
    const int sy=sine[wrap_angle(angle_y)],cy=sine[wrap_angle(angle_y+16)];
    const int sz=sine[wrap_angle(angle_z)],cz=sine[wrap_angle(angle_z+16)];
    unsigned int i;int x,y;
    for(y=0;y<VIEW_H;++y)for(x=0;x<VIEW_W;++x) {
        const unsigned int at=((unsigned int)y*VIEW_W+(unsigned int)x)*3u;
        p[at]=(unsigned char)(4+y/28);p[at+1u]=(unsigned char)(12+y/18);p[at+2u]=(unsigned char)(25+y/7);
    }
    for(x=0;x<VIEW_W;x+=16)for(y=18;y<112;y+=16)put_pixel(p,x,y,18,40,58);
    for(i=0;i<mesh.vertex_count;++i) {
        const int vx=mesh.vertex[i][0],vy=mesh.vertex[i][1],vz=mesh.vertex[i][2];
        const int y1=qmul(vy,cx)-qmul(vz,sx);
        const int z1=qmul(vy,sx)+qmul(vz,cx);
        const int x2=qmul(vx,cy)+qmul(z1,sy);
        const int z2=-qmul(vx,sy)+qmul(z1,cy);
        const int x3=qmul(x2,cz)-qmul(y1,sz);
        const int y3=qmul(x2,sz)+qmul(y1,cz);
        int camera=z2+150;
        if(camera<24)camera=24;
        projected[i].x=80+(x3*zoom)/camera;
        projected[i].y=66-(y3*zoom)/camera;
        projected[i].z=camera;
    }
    if(show_wire)for(i=0;i<mesh.edge_count;++i) {
        const ScreenVertex* a=&projected[mesh.edge[i][0]];
        const ScreenVertex* b=&projected[mesh.edge[i][1]];
        const unsigned char r=(unsigned char)(40u+(unsigned int)(a->z+b->z)%40u);
        draw_line(p,a->x,a->y,b->x,b->y,r,184,232);
    }
    for(i=0;i<mesh.vertex_count;++i) {
        const ScreenVertex* v=&projected[i];
        const unsigned char r=i==mesh.selected?255u:74u;
        const unsigned char g=i==mesh.selected?226u:192u;
        const unsigned char b=i==mesh.selected?88u:220u;
        fill_rect(p,v->x-2,v->y-2,5,5,r,g,b);
    }
    fill_rect(p,0,0,VIEW_W,16,8,27,46);
    fill_rect(p,0,114,VIEW_W,30,8,23,38);
    draw_text(p,4,5,"KIX MESH STUDIO",112,218,255);
    draw_text(p,4,19,mesh.kind==0u?"CUBE":(mesh.kind==1u?"PYRAMID":"OCTAHEDRON"),229,242,255);
    draw_text(p,54,19,"V",145,190,219);draw_number(p,59,19,mesh.vertex_count,145,190,219);
    draw_text(p,76,19,"SEL",145,190,219);draw_number(p,91,19,mesh.selected,255,226,92);
    draw_text(p,109,19,mesh.axis==0u?"X":(mesh.axis==1u?"Y":"Z"),255,226,92);
    draw_text(p,4,118,"1 CUBE 2 PYRA 3 OCTA",176,212,234);
    draw_text(p,4,125,"ARROWS ROTATE Q E ROLL",176,212,234);
    draw_text(p,4,132,"TAB VERT A D MOVE X Y Z",176,212,234);
    draw_text(p,4,139,"S SAVE W WIREF + - ZOOM",176,212,234);
}
static unsigned int append_text(char* out,unsigned int n,const char* value) {
    while(*value&&n<3000u)out[n++]=*value++;
    return n;
}
static unsigned int append_number(char* out,unsigned int n,int value) {
    char digits[12];unsigned int count=0,mag;
    if(value<0){if(n<3000u)out[n++]='-';mag=(unsigned int)(-(value+1))+1u;}
    else mag=(unsigned int)value;
    do{digits[count++]=(char)('0'+mag%10u);mag/=10u;}while(mag&&count<sizeof(digits));
    while(count&&n<3000u)out[n++]=digits[--count];
    return n;
}
static void save_model(const KixProgramAPI* api) {
    char* data=(char*)api->alloc(4096u);unsigned int n=0,i;
    if(!data){api->puts("KIXMESH: cannot allocate export buffer.\n");return;}
    n=append_text(data,n,"KIXMESH 1\nVERTICES ");
    n=append_number(data,n,(int)mesh.vertex_count);data[n++]='\n';
    for(i=0;i<mesh.vertex_count;++i) {
        n=append_number(data,n,mesh.vertex[i][0]);data[n++]=' ';
        n=append_number(data,n,mesh.vertex[i][1]);data[n++]=' ';
        n=append_number(data,n,mesh.vertex[i][2]);data[n++]='\n';
    }
    n=append_text(data,n,"EDGES ");n=append_number(data,n,(int)mesh.edge_count);data[n++]='\n';
    for(i=0;i<mesh.edge_count;++i) {
        n=append_number(data,n,(int)mesh.edge[i][0]);data[n++]=' ';
        n=append_number(data,n,(int)mesh.edge[i][1]);data[n++]='\n';
    }
    if(n>8192u||api->file_write("MODEL.KXM",(const unsigned char*)data,n)!=0)
        api->puts("KIXMESH: export failed; root .KXM files only.\n");
    else api->puts("KIXMESH_SAVE_PASS\n");
    api->free(data);
}
static void handle_key(const KixProgramAPI* api,int key,int* done) {
    if(key==27){*done=1;return;}
    if(key==KIX_KEY_LEFT)angle_y-=2;
    else if(key==KIX_KEY_RIGHT)angle_y+=2;
    else if(key==KIX_KEY_UP)angle_x-=2;
    else if(key==KIX_KEY_DOWN)angle_x+=2;
    else if(key=='q'||key=='Q')angle_z-=2;
    else if(key=='e'||key=='E')angle_z+=2;
    else if(key=='+'||key=='='){if(zoom<180)zoom+=5;}
    else if(key=='-'){if(zoom>50)zoom-=5;}
    else if(key=='1')create_mesh(0u);
    else if(key=='2')create_mesh(1u);
    else if(key=='3')create_mesh(2u);
    else if(key==9)mesh.selected=(mesh.selected+1u)%mesh.vertex_count;
    else if(key=='x'||key=='X')mesh.axis=0u;
    else if(key=='y'||key=='Y')mesh.axis=1u;
    else if(key=='z'||key=='Z')mesh.axis=2u;
    else if(key=='a'||key=='A') {
        int* value=&mesh.vertex[mesh.selected][mesh.axis];
        if(*value>-126)*value-=2;
    } else if(key=='d'||key=='D') {
        int* value=&mesh.vertex[mesh.selected][mesh.axis];
        if(*value<126)*value+=2;
    }
    else if(key=='w'||key=='W')show_wire=!show_wire;
    else if(key==' ')auto_rotate=!auto_rotate;
    else if(key=='r'||key=='R'){create_mesh(mesh.kind);reset_view();}
    else if(key=='s'||key=='S')save_model(api);
}
void _start(const KixProgramAPI* api) {
    unsigned char* pixels;
    unsigned int window;
    int done=0,first=1;
    if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||
       !api->gui_poll_key||!api->gui_close||!api->sleep||!api->file_write)return;
    pixels=(unsigned char*)api->alloc(RGB_BYTES);
    if(!pixels){api->puts("KIXMESH: framebuffer allocation failed.\n");return;}
    create_mesh(0u);reset_view();
    window=api->gui_open("KIX MESH STUDIO - 3D MODEL EDITOR");
    if(!window){api->puts("KIXMESH: graphics window unavailable.\n");api->free(pixels);return;}
    api->puts("KIXMESH: 3D mesh editor ready. S saves MODEL.KXM; Escape exits.\n");
    while(!done) {
        int key;
        while((key=api->gui_poll_key(window))!=-1)handle_key(api,key,&done);
        if(done)break;
        render(pixels);
        if(api->gui_blit(window,pixels,VIEW_W,VIEW_H)!=0)break;
        if(first){api->puts("KIXMESH_FRAME_PASS\n");first=0;}
        if(auto_rotate){angle_y=(angle_y+1)&63;angle_x=(angle_x+1)&63;}
        api->sleep(1u);
    }
    (void)api->gui_close(window);
    api->puts("KIXMESH_DONE\n");
    api->free(pixels);
}
