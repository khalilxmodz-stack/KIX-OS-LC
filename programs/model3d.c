#include "kix_program.h"

#define VIEW_W 160
#define VIEW_H 144
#define PIXELS (VIEW_W * VIEW_H)
#define RGB_BYTES (PIXELS * 3)
#define MAX_VERTICES 16
#define MAX_EDGES 32

typedef struct Mesh {
    int vertex[MAX_VERTICES][3];
    unsigned char edge[MAX_EDGES][2];
    unsigned char vertex_color[MAX_VERTICES];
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

typedef struct ModelState {
    Mesh mesh;
    int angle_x, angle_y, angle_z, zoom, auto_rotate, show_wire, show_grid, show_axes;
    int preview, camera_x, camera_y, camera_z, camera_yaw, camera_pitch, move_speed, camera_moves;
    int mouse_x,mouse_y,mouse_buttons,mouse_valid,drag_vertex,paint_mode,paint_color,last_mouse_x,last_mouse_y;
} ModelState;

static const unsigned char palette[6][3]={{74,192,220},{244,195,79},{83,210,139},{181,138,245},{240,107,112},{243,245,250}};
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
static void add_edge(ModelState* state,unsigned int a,unsigned int b) {
    if(state->mesh.edge_count>=MAX_EDGES)return;
    state->mesh.edge[state->mesh.edge_count][0]=(unsigned char)a;
    state->mesh.edge[state->mesh.edge_count][1]=(unsigned char)b;
    ++state->mesh.edge_count;
}
static void set_vertex(ModelState* state,unsigned int n,int x,int y,int z) {
    state->mesh.vertex[n][0]=x;state->mesh.vertex[n][1]=y;state->mesh.vertex[n][2]=z;
}
static void create_mesh(ModelState* state,unsigned int kind) {
    state->mesh.kind=kind;state->mesh.selected=0;state->mesh.axis=0;state->mesh.edge_count=0;
    for(unsigned int color=0;color<MAX_VERTICES;++color)state->mesh.vertex_color[color]=0u;
    if(kind==0u) {
        state->mesh.vertex_count=8u;
        set_vertex(state,0,-32,-32,-32);set_vertex(state,1,32,-32,-32);
        set_vertex(state,2,32,32,-32);set_vertex(state,3,-32,32,-32);
        set_vertex(state,4,-32,-32,32);set_vertex(state,5,32,-32,32);
        set_vertex(state,6,32,32,32);set_vertex(state,7,-32,32,32);
        add_edge(state,0,1);add_edge(state,1,2);add_edge(state,2,3);add_edge(state,3,0);
        add_edge(state,4,5);add_edge(state,5,6);add_edge(state,6,7);add_edge(state,7,4);
        add_edge(state,0,4);add_edge(state,1,5);add_edge(state,2,6);add_edge(state,3,7);
    } else if(kind==1u) {
        state->mesh.vertex_count=5u;
        set_vertex(state,0,-38,-28,-32);set_vertex(state,1,38,-28,-32);
        set_vertex(state,2,38,-28,32);set_vertex(state,3,-38,-28,32);set_vertex(state,4,0,42,0);
        add_edge(state,0,1);add_edge(state,1,2);add_edge(state,2,3);add_edge(state,3,0);
        add_edge(state,0,4);add_edge(state,1,4);add_edge(state,2,4);add_edge(state,3,4);
    } else if(kind==2u) {
        state->mesh.vertex_count=6u;
        set_vertex(state,0,0,42,0);set_vertex(state,1,0,-42,0);
        set_vertex(state,2,-38,0,0);set_vertex(state,3,0,0,-38);
        set_vertex(state,4,38,0,0);set_vertex(state,5,0,0,38);
        add_edge(state,0,2);add_edge(state,0,3);add_edge(state,0,4);add_edge(state,0,5);
        add_edge(state,1,2);add_edge(state,1,3);add_edge(state,1,4);add_edge(state,1,5);
        add_edge(state,2,3);add_edge(state,3,4);add_edge(state,4,5);add_edge(state,5,2);
    } else {
        static const int ring_x[8]={0,28,40,28,0,-28,-40,-28};
        static const int ring_z[8]={40,28,0,-28,-40,-28,0,28};
        state->mesh.vertex_count=16u;
        for(unsigned int i=0;i<8u;++i){
            set_vertex(state,i,ring_x[i],-32,ring_z[i]);
            set_vertex(state,i+8u,ring_x[i],32,ring_z[i]);
        }
        for(unsigned int i=0;i<8u;++i){
            const unsigned int next=(i+1u)&7u;
            add_edge(state,i,next);add_edge(state,i+8u,next+8u);add_edge(state,i,i+8u);
        }
    }
}
static void reset_view(ModelState* state) {
    state->angle_x=0;state->angle_y=0;state->angle_z=0;state->zoom=110;state->auto_rotate=0;state->show_wire=1;state->show_grid=1;state->show_axes=1;
    state->mouse_x=-1;state->mouse_y=-1;state->last_mouse_x=-1;state->last_mouse_y=-1;state->mouse_buttons=0;state->mouse_valid=0;state->drag_vertex=0;state->paint_mode=0;state->paint_color=0;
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
static void project_mesh(const ModelState* state,ScreenVertex* projected) {
    const int sx=sine[wrap_angle(state->angle_x)],cx=sine[wrap_angle(state->angle_x+16)];
    const int sy=sine[wrap_angle(state->angle_y)],cy=sine[wrap_angle(state->angle_y+16)];
    const int sz=sine[wrap_angle(state->angle_z)],cz=sine[wrap_angle(state->angle_z+16)];
    unsigned int i;
    for(i=0;i<state->mesh.vertex_count;++i) {
        const int vx=state->mesh.vertex[i][0],vy=state->mesh.vertex[i][1],vz=state->mesh.vertex[i][2];
        const int y1=qmul(vy,cx)-qmul(vz,sx);
        const int z1=qmul(vy,sx)+qmul(vz,cx);
        const int x2=qmul(vx,cy)+qmul(z1,sy);
        const int z2=-qmul(vx,sy)+qmul(z1,cy);
        const int x3=qmul(x2,cz)-qmul(y1,sz);
        const int y3=qmul(x2,sz)+qmul(y1,cz);
        int camera=z2+150;
        int screen_x=x3,screen_y=y3;
        if(state->preview) {
            const int dx=x3-state->camera_x;
            const int dy=y3-state->camera_y;
            const int dz=z2-state->camera_z;
            const int yaw_s=sine[wrap_angle(state->camera_yaw)];
            const int yaw_c=sine[wrap_angle(state->camera_yaw+16)];
            const int pitch_s=sine[wrap_angle(state->camera_pitch)];
            const int pitch_c=sine[wrap_angle(state->camera_pitch+16)];
            const int side=qmul(dx,yaw_c)-qmul(dz,yaw_s);
            const int depth=qmul(dx,yaw_s)+qmul(dz,yaw_c);
            screen_y=qmul(dy,pitch_c)-qmul(depth,pitch_s);
            camera=qmul(depth,pitch_c)+qmul(dy,pitch_s);
            screen_x=side;
            if(camera<12)camera=12;
        } else if(camera<24)camera=24;
        projected[i].x=80+(screen_x*state->zoom)/camera;
        projected[i].y=66-(screen_y*state->zoom)/camera;
        projected[i].z=camera;
    }
}
static void render(unsigned char* p,const ModelState* state) {
    ScreenVertex projected[MAX_VERTICES];
    const int sx=sine[wrap_angle(state->angle_x)],cx=sine[wrap_angle(state->angle_x+16)];
    const int sy=sine[wrap_angle(state->angle_y)],cy=sine[wrap_angle(state->angle_y+16)];
    const int sz=sine[wrap_angle(state->angle_z)],cz=sine[wrap_angle(state->angle_z+16)];
    unsigned int i;int x,y;
    for(y=0;y<VIEW_H;++y)for(x=0;x<VIEW_W;++x) {
        const unsigned int at=((unsigned int)y*VIEW_W+(unsigned int)x)*3u;
        p[at]=(unsigned char)(4+y/28);p[at+1u]=(unsigned char)(12+y/18);p[at+2u]=(unsigned char)(25+y/7);
    }
    if(state->show_grid)for(x=0;x<VIEW_W;x+=16)for(y=18;y<112;y+=16)put_pixel(p,x,y,18,40,58);
    if(state->show_axes){draw_line(p,80,18,80,111,49,82,105);draw_line(p,0,66,159,66,49,82,105);}
    for(i=0;i<state->mesh.vertex_count;++i) {
        const int vx=state->mesh.vertex[i][0],vy=state->mesh.vertex[i][1],vz=state->mesh.vertex[i][2];
        const int y1=qmul(vy,cx)-qmul(vz,sx);
        const int z1=qmul(vy,sx)+qmul(vz,cx);
        const int x2=qmul(vx,cy)+qmul(z1,sy);
        const int z2=-qmul(vx,sy)+qmul(z1,cy);
        const int x3=qmul(x2,cz)-qmul(y1,sz);
        const int y3=qmul(x2,sz)+qmul(y1,cz);
        int camera=z2+150;
        int screen_x=x3,screen_y=y3;
        if(state->preview) {
            const int dx=x3-state->camera_x;
            const int dy=y3-state->camera_y;
            const int dz=z2-state->camera_z;
            const int yaw_s=sine[wrap_angle(state->camera_yaw)];
            const int yaw_c=sine[wrap_angle(state->camera_yaw+16)];
            const int pitch_s=sine[wrap_angle(state->camera_pitch)];
            const int pitch_c=sine[wrap_angle(state->camera_pitch+16)];
            const int side=qmul(dx,yaw_c)-qmul(dz,yaw_s);
            const int depth=qmul(dx,yaw_s)+qmul(dz,yaw_c);
            screen_y=qmul(dy,pitch_c)-qmul(depth,pitch_s);
            camera=qmul(depth,pitch_c)+qmul(dy,pitch_s);
            screen_x=side;
            if(camera<12)camera=12;
        } else if(camera<24)camera=24;
        projected[i].x=80+(screen_x*state->zoom)/camera;
        projected[i].y=66-(screen_y*state->zoom)/camera;
        projected[i].z=camera;
    }
    if(state->show_wire)for(i=0;i<state->mesh.edge_count;++i) {
        const ScreenVertex* a=&projected[state->mesh.edge[i][0]];
        const ScreenVertex* b=&projected[state->mesh.edge[i][1]];
        const unsigned char r=(unsigned char)(40u+(unsigned int)(a->z+b->z)%40u);
        draw_line(p,a->x,a->y,b->x,b->y,r,184,232);
    }
    for(i=0;i<state->mesh.vertex_count;++i) {
        const ScreenVertex* v=&projected[i];
        const unsigned char r=i==state->mesh.selected?255u:palette[state->mesh.vertex_color[i]][0];
        const unsigned char g=i==state->mesh.selected?226u:palette[state->mesh.vertex_color[i]][1];
        const unsigned char b=i==state->mesh.selected?88u:palette[state->mesh.vertex_color[i]][2];
        fill_rect(p,v->x-2,v->y-2,5,5,r,g,b);
    }
    fill_rect(p,0,0,VIEW_W,16,8,27,46);
    fill_rect(p,0,114,VIEW_W,30,8,23,38);
    draw_text(p,4,5,"KIX MESH STUDIO",112,218,255);
    draw_text(p,4,19,state->mesh.kind==0u?"CUBE":(state->mesh.kind==1u?"PYRAMID":(state->mesh.kind==2u?"OCTAHEDRON":"CYLINDER")),229,242,255);
    draw_text(p,54,19,"V",145,190,219);draw_number(p,59,19,state->mesh.vertex_count,145,190,219);
    draw_text(p,76,19,"SEL",145,190,219);draw_number(p,91,19,state->mesh.selected,255,226,92);
    draw_text(p,109,19,state->mesh.axis==0u?"X":(state->mesh.axis==1u?"Y":"Z"),255,226,92);
    if(state->preview) {
        draw_text(p,4,118,"RUN MODE  FREE CAMERA",112,232,170);
        draw_text(p,4,125,"WASD MOVE  Q E UP DOWN",176,212,234);
        draw_text(p,4,132,"ARROWS LOOK  +/- SPEED",176,212,234);
        draw_text(p,4,139,"P EDIT  ESC EXIT",255,226,92);
        put_pixel(p,79,65,255,255,255);put_pixel(p,80,65,255,255,255);
        put_pixel(p,79,66,255,255,255);put_pixel(p,80,66,255,255,255);
    } else {
        draw_text(p,4,118,"1 2 3 4 PRIMITIVE ARROWS ORBIT",176,212,234);
        draw_text(p,4,125,"TAB SELECT X Y Z AXIS A D MOVE",176,212,234);
        draw_text(p,4,132,"W WIREF G GRID H AXES SPACE AUTO",176,212,234);
        draw_text(p,4,139,state->paint_mode?"PAINT ON [ ] COLOR P RUN S SAVE":"C PAINT P RUN S SAVE +/- ZOOM",176,212,234);
    }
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
static void save_model(const KixProgramAPI* api,const ModelState* state) {
    char* data=(char*)api->alloc(4096u);unsigned int n=0,i;
    if(!data){api->puts("KIXMESH: cannot allocate export buffer.\n");return;}
    n=append_text(data,n,"KIXMESH 2\nVERTICES ");
    n=append_number(data,n,(int)state->mesh.vertex_count);data[n++]='\n';
    for(i=0;i<state->mesh.vertex_count;++i) {
        n=append_number(data,n,state->mesh.vertex[i][0]);data[n++]=' ';
        n=append_number(data,n,state->mesh.vertex[i][1]);data[n++]=' ';
        n=append_number(data,n,state->mesh.vertex[i][2]);data[n++]=' ';
        n=append_number(data,n,(int)palette[state->mesh.vertex_color[i]][0]);data[n++]=' ';
        n=append_number(data,n,(int)palette[state->mesh.vertex_color[i]][1]);data[n++]=' ';
        n=append_number(data,n,(int)palette[state->mesh.vertex_color[i]][2]);data[n++]='\n';
    }
    n=append_text(data,n,"EDGES ");n=append_number(data,n,(int)state->mesh.edge_count);data[n++]='\n';
    for(i=0;i<state->mesh.edge_count;++i) {
        n=append_number(data,n,(int)state->mesh.edge[i][0]);data[n++]=' ';
        n=append_number(data,n,(int)state->mesh.edge[i][1]);data[n++]='\n';
    }
    if(n>8192u||api->file_write("MODEL.KXM",(const unsigned char*)data,n)!=0)
        api->puts("KIXMESH: export failed; root .KXM files only.\n");
    else api->puts("KIXMESH_SAVE_PASS\n");
    api->free(data);
}
static int poll_mouse(const KixProgramAPI* api,ModelState* state,unsigned int window) {
    unsigned int x=0xFFFFFFFFu,y=0xFFFFFFFFu,buttons=0u;
    const unsigned int previous=(unsigned int)state->mouse_buttons;
    int changed=0;
    if(!api->gui_poll_mouse||api->gui_poll_mouse(window,&x,&y,&buttons)!=0)return 0;
    state->mouse_valid=(x<VIEW_W&&y<VIEW_H)?1:0;
    state->mouse_x=state->mouse_valid?(int)x:-1;state->mouse_y=state->mouse_valid?(int)y:-1;
    if(!state->mouse_valid)state->drag_vertex=0;
    if(state->mouse_valid&&state->mouse_x!=state->last_mouse_x)changed=1;
    if(state->mouse_valid&&state->mouse_y!=state->last_mouse_y)changed=1;
    if(state->mouse_valid&&state->last_mouse_x>=0&&state->last_mouse_y>=0&&(buttons&2u)&&(previous&2u)){
        const int dx=state->mouse_x-state->last_mouse_x,dy=state->mouse_y-state->last_mouse_y;
        if(state->preview){state->camera_yaw+=dx/2;state->camera_pitch+=dy/2;if(state->camera_pitch>14)state->camera_pitch=14;if(state->camera_pitch< -14)state->camera_pitch=-14;}
        else{state->angle_y+=dx/2;state->angle_x+=dy/2;}
        if(dx||dy)changed=1;
    }
    if(state->mouse_valid&&(buttons&1u)){
        ScreenVertex projected[MAX_VERTICES];project_mesh(state,projected);
        if(!(previous&1u)){
            int best=-1,best_distance=14*14;
            for(unsigned int i=0;i<state->mesh.vertex_count;++i){
                const int dx=projected[i].x-state->mouse_x,dy=projected[i].y-state->mouse_y;
                const int distance=dx*dx+dy*dy;
                if(distance<best_distance){best=(int)i;best_distance=distance;}
            }
            if(best>=0){state->mesh.selected=(unsigned int)best;state->drag_vertex=1;changed=1;
                if(state->paint_mode)state->mesh.vertex_color[best]=(unsigned char)state->paint_color;}
        }else if(state->drag_vertex&&!state->preview){
            const int dx=state->mouse_x-state->last_mouse_x,dy=state->mouse_y-state->last_mouse_y;
            if(state->paint_mode)state->mesh.vertex_color[state->mesh.selected]=(unsigned char)state->paint_color;
            else{
                int* v=state->mesh.vertex[state->mesh.selected];
                if(state->mesh.axis==0u)v[0]+=dx*2;else if(state->mesh.axis==1u)v[1]-=dy*2;else v[2]+=dx*2;
                if(v[0]>120)v[0]=120;
                if(v[0]<-120)v[0]=-120;
                if(v[1]>120)v[1]=120;
                if(v[1]<-120)v[1]=-120;
                if(v[2]>120)v[2]=120;
                if(v[2]<-120)v[2]=-120;
            }
            if(dx||dy)changed=1;
        }
    }else if(!(buttons&1u))state->drag_vertex=0;
    if(buttons!=previous)changed=1;
    state->mouse_buttons=(int)buttons;state->last_mouse_x=state->mouse_x;state->last_mouse_y=state->mouse_y;
    return changed;
}

static void handle_key(const KixProgramAPI* api,ModelState* state,int key,int* done) {
    if(key==27) {
        if(state->preview){state->preview=0;api->puts("KIXMESH_EDIT_PASS\\n");return;}
        *done=1;return;
    }
    if(state->preview) {
        const int yaw_s=sine[wrap_angle(state->camera_yaw)];
        const int yaw_c=sine[wrap_angle(state->camera_yaw+16)];
        const int step=state->move_speed;
        if(key=='p'||key=='P'){state->preview=0;api->puts("KIXMESH_EDIT_PASS\\n");return;}
        if(key==KIX_KEY_LEFT)state->camera_yaw-=2;
        else if(key==KIX_KEY_RIGHT)state->camera_yaw+=2;
        else if(key==KIX_KEY_UP){if(state->camera_pitch<14)state->camera_pitch+=2;}
        else if(key==KIX_KEY_DOWN){if(state->camera_pitch>-14)state->camera_pitch-=2;}
        else if(key=='w'||key=='W'){state->camera_x+=qmul(step,yaw_s);state->camera_z+=qmul(step,yaw_c);}
        else if(key=='s'||key=='S'){state->camera_x-=qmul(step,yaw_s);state->camera_z-=qmul(step,yaw_c);}
        else if(key=='d'||key=='D'){state->camera_x+=qmul(step,yaw_c);state->camera_z-=qmul(step,yaw_s);}
        else if(key=='a'||key=='A'){state->camera_x-=qmul(step,yaw_c);state->camera_z+=qmul(step,yaw_s);}
        else if(key=='q'||key=='Q')state->camera_y+=step;
        else if(key=='e'||key=='E')state->camera_y-=step;
        if((key=='w'||key=='W'||key=='a'||key=='A'||key=='s'||key=='S'||key=='d'||key=='D'||key=='q'||key=='Q'||key=='e'||key=='E')&&state->camera_moves==0){
            state->camera_moves=1;api->puts("KIXMESH_CAMERA_MOVE_PASS\\n");
        }
        else if(key=='+'||key=='='){if(state->move_speed<24)state->move_speed+=1;}
        else if(key=='-'){if(state->move_speed>1)state->move_speed-=1;}
        return;
    }
    if(key=='p'||key=='P') {
        state->preview=1;
        state->camera_x=0;state->camera_y=0;state->camera_z=-190;
        state->camera_yaw=0;state->camera_pitch=0;state->camera_moves=0;
        if(!state->move_speed)state->move_speed=5;
        api->puts("KIXMESH_PREVIEW_PASS\\n");
        return;
    }
    if(key==KIX_KEY_LEFT)state->angle_y-=2;
    else if(key==KIX_KEY_RIGHT)state->angle_y+=2;
    else if(key==KIX_KEY_UP)state->angle_x-=2;
    else if(key==KIX_KEY_DOWN)state->angle_x+=2;
    else if(key=='q'||key=='Q')state->angle_z-=2;
    else if(key=='e'||key=='E')state->angle_z+=2;
    else if(key=='+'||key=='='){if(state->zoom<180)state->zoom+=5;}
    else if(key=='-'){if(state->zoom>50)state->zoom-=5;}
    else if(key=='1')create_mesh(state,0u);
    else if(key=='2')create_mesh(state,1u);
    else if(key=='3')create_mesh(state,2u);
    else if(key=='4'){create_mesh(state,3u);api->puts("KIXMESH_CYLINDER_PASS\\n");}
    else if(key==9)state->mesh.selected=(state->mesh.selected+1u)%state->mesh.vertex_count;
    else if(key=='x'||key=='X')state->mesh.axis=0u;
    else if(key=='y'||key=='Y')state->mesh.axis=1u;
    else if(key=='z'||key=='Z')state->mesh.axis=2u;
    else if(key=='a'||key=='A') {
        int* value=&state->mesh.vertex[state->mesh.selected][state->mesh.axis];
        if(*value>-126)*value-=2;
    } else if(key=='d'||key=='D') {
        int* value=&state->mesh.vertex[state->mesh.selected][state->mesh.axis];
        if(*value<126)*value+=2;
    }
    else if(key=='w'||key=='W')state->show_wire=!state->show_wire;
    else if(key=='g'||key=='G')state->show_grid=!state->show_grid;
    else if(key=='h'||key=='H')state->show_axes=!state->show_axes;
    else if(key=='c'||key=='C'){state->paint_mode=!state->paint_mode;api->puts(state->paint_mode?"KIXMESH_PAINT_MODE_PASS\\n":"KIXMESH_EDIT_TOOLS_PASS\\n");}
    else if(key=='[')state->paint_color=(state->paint_color+5)%6;
    else if(key==']')state->paint_color=(state->paint_color+1)%6;
    else if(key==' ')state->auto_rotate=!state->auto_rotate;
    else if(key=='r'||key=='R'){create_mesh(state,state->mesh.kind);reset_view(state);}
    else if(key=='s'||key=='S')save_model(api,state);
}
void _start(const KixProgramAPI* api) {
    unsigned char* pixels;
    ModelState* state;
    unsigned int window,i;
    int done=0,first=1;
    if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||
       !api->gui_poll_key||!api->gui_poll_mouse||!api->gui_close||!api->sleep||!api->file_write)return;
    pixels=(unsigned char*)api->alloc(RGB_BYTES);
    state=(ModelState*)api->alloc((unsigned int)sizeof(ModelState));
    if(!pixels||!state) {
        api->puts("KIXMESH: allocation failed.\\n");
        if(pixels)api->free(pixels);
        if(state)api->free(state);
        return;
    }
    {
        unsigned char* bytes=(unsigned char*)state;
        for(i=0;i<sizeof(ModelState);++i)bytes[i]=0;
    }
    create_mesh(state,0u);
    reset_view(state);
    state->move_speed=5;
    window=api->gui_open("KIX MESH STUDIO - 3D MODEL EDITOR");
    if(!window) {
        api->puts("KIXMESH: graphics window unavailable.\\n");
        api->free(state);api->free(pixels);return;
    }
    api->puts("KIXMESH: drag vertices with left mouse; right-drag rotates; C paints; P runs free camera.\\n");
    {unsigned int mx=0u,my=0u,buttons=0u;if(api->gui_poll_mouse(window,&mx,&my,&buttons)==0)api->puts("KIXMESH_MOUSE_API_PASS\\n");}
    while(!done) {
        int key;
        while((key=api->gui_poll_key(window))!=-1)
            handle_key(api,state,key,&done);
        if(done)break;
        (void)poll_mouse(api,state,window);
        render(pixels,state);
        if(api->gui_blit(window,pixels,VIEW_W,VIEW_H)!=0)break;
        if(first){api->puts("KIXMESH_FRAME_PASS\\n");first=0;}
        if(state->auto_rotate) {
            state->angle_y=(state->angle_y+1)&63;
            state->angle_x=(state->angle_x+1)&63;
        }
        api->sleep(1u);
    }
    (void)api->gui_close(window);
    api->puts("KIXMESH_DONE\\n");
    api->free(state);
    api->free(pixels);
}
