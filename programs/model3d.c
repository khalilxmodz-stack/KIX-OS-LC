#include "kixgl.h"
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#define VIEW_W KIXGL_MAX_WIDTH
#define VIEW_H KIXGL_MAX_HEIGHT
#define MAX_VERTICES 16
#define MAX_EDGES 64
#define MAX_FACES 40
typedef struct Mesh {int vertex[MAX_VERTICES][3];unsigned char edge[MAX_EDGES][2],face[MAX_FACES][3],vertex_color[MAX_VERTICES];unsigned int vertex_count,edge_count,face_count,kind,selected,axis;}Mesh;
typedef struct ModelState {
 KixGLContext gl;Mesh mesh;
 Mesh undo_history[8],redo_history[8];unsigned int undo_count,redo_count,snap_enabled;
 int angle_x,angle_y,angle_z,zoom,auto_rotate,show_wire,show_grid,show_axes,show_faces,view_preset;
 int preview,camera_x,camera_y,camera_z,camera_yaw,camera_pitch,move_speed,camera_moves;
 int mouse_x,mouse_y,mouse_buttons,last_mouse_x,last_mouse_y,drag_vertex,drag_light;
 int paint_mode,paint_color,light_mode,light_enabled,light_type,light_x,light_y,light_z;
 int light_intensity,light_radius,ambient,fps,frames_in_window,last_fps_tick,dirty;
}ModelState;
static const unsigned char font[36][5]={
 {2,5,7,5,5},{6,5,6,5,6},{3,4,4,4,3},{6,5,5,5,6},{7,4,6,4,7},{7,4,6,4,4},
 {3,4,5,5,3},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,2},{5,5,6,5,5},{4,4,4,4,7},
 {5,7,7,5,5},{5,7,7,7,5},{2,5,5,5,2},{6,5,6,4,4},{2,5,5,7,3},{6,5,6,5,5},
 {3,4,2,1,6},{7,2,2,2,2},{5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},
 {5,5,2,2,2},{7,1,2,4,7},{7,5,5,5,7},{2,6,2,2,7},{6,1,2,4,7},{6,1,2,1,6},
 {5,5,7,1,1},{7,4,6,1,6},{3,4,7,5,7},{7,1,2,2,2},{7,5,7,5,7},{7,5,7,1,6}
};
static const unsigned char palette[6][3]={{74,192,220},{244,195,79},{83,210,139},{181,138,245},{240,107,112},{243,245,250}};
static int clampi(int v,int lo,int hi){return v<lo?lo:(v>hi?hi:v);}
static int absolute(int v){return v<0?-v:v;}
static void add_edge(ModelState* s,unsigned int a,unsigned int b){if(s->mesh.edge_count<MAX_EDGES){unsigned int n=s->mesh.edge_count++;s->mesh.edge[n][0]=(unsigned char)a;s->mesh.edge[n][1]=(unsigned char)b;}}
static void add_face(ModelState* s,unsigned int a,unsigned int b,unsigned int c){if(s->mesh.face_count<MAX_FACES){unsigned int n=s->mesh.face_count++;s->mesh.face[n][0]=(unsigned char)a;s->mesh.face[n][1]=(unsigned char)b;s->mesh.face[n][2]=(unsigned char)c;}}
static void set_vertex(ModelState* s,unsigned int n,int x,int y,int z){s->mesh.vertex[n][0]=x;s->mesh.vertex[n][1]=y;s->mesh.vertex[n][2]=z;s->mesh.vertex_color[n]=0;}
static void push_snapshot(Mesh history[8],unsigned int* count,const Mesh* mesh){
 if(*count>=8u){for(unsigned int i=1;i<8u;++i)history[i-1u]=history[i];*count=7u;}
 history[(*count)++]=*mesh;
}
static void record_mesh(ModelState* s){push_snapshot(s->undo_history,&s->undo_count,&s->mesh);s->redo_count=0;}
static void clamp_selection(Mesh* mesh){if(!mesh->vertex_count)mesh->vertex_count=1u;if(mesh->selected>=mesh->vertex_count)mesh->selected=mesh->vertex_count-1u;}
static int undo_mesh(ModelState* s){if(!s->undo_count)return 0;push_snapshot(s->redo_history,&s->redo_count,&s->mesh);s->mesh=s->undo_history[--s->undo_count];clamp_selection(&s->mesh);return 1;}
static int redo_mesh(ModelState* s){if(!s->redo_count)return 0;push_snapshot(s->undo_history,&s->undo_count,&s->mesh);s->mesh=s->redo_history[--s->redo_count];clamp_selection(&s->mesh);return 1;}
static int snap_value(int value){return value>=0?((value+2)/5)*5:-(((-value)+2)/5)*5;}
static void create_mesh(ModelState* s,unsigned int kind){
 s->mesh.kind=kind;s->mesh.selected=0;s->mesh.axis=0;s->mesh.edge_count=0;s->mesh.face_count=0;
 if(kind==0u){
  s->mesh.vertex_count=8;
  set_vertex(s,0,-40,-40,-40);set_vertex(s,1,40,-40,-40);set_vertex(s,2,40,40,-40);set_vertex(s,3,-40,40,-40);
  set_vertex(s,4,-40,-40,40);set_vertex(s,5,40,-40,40);set_vertex(s,6,40,40,40);set_vertex(s,7,-40,40,40);
  add_edge(s,0,1);add_edge(s,1,2);add_edge(s,2,3);add_edge(s,3,0);add_edge(s,4,5);add_edge(s,5,6);add_edge(s,6,7);add_edge(s,7,4);
  add_edge(s,0,4);add_edge(s,1,5);add_edge(s,2,6);add_edge(s,3,7);
  add_face(s,0,3,2);add_face(s,0,2,1);add_face(s,4,5,6);add_face(s,4,6,7);
  add_face(s,1,2,6);add_face(s,1,6,5);add_face(s,0,4,7);add_face(s,0,7,3);
  add_face(s,3,7,6);add_face(s,3,6,2);add_face(s,0,1,5);add_face(s,0,5,4);
 }else if(kind==1u){
  s->mesh.vertex_count=5;set_vertex(s,0,-42,-32,-38);set_vertex(s,1,42,-32,-38);set_vertex(s,2,42,-32,38);set_vertex(s,3,-42,-32,38);set_vertex(s,4,0,48,0);
  add_edge(s,0,1);add_edge(s,1,2);add_edge(s,2,3);add_edge(s,3,0);add_edge(s,0,4);add_edge(s,1,4);add_edge(s,2,4);add_edge(s,3,4);
  add_face(s,0,2,1);add_face(s,0,3,2);add_face(s,0,4,1);add_face(s,1,4,2);add_face(s,2,4,3);add_face(s,3,4,0);
 }else if(kind==2u){
  s->mesh.vertex_count=6;set_vertex(s,0,0,48,0);set_vertex(s,1,0,-48,0);set_vertex(s,2,-42,0,0);set_vertex(s,3,0,0,-42);set_vertex(s,4,42,0,0);set_vertex(s,5,0,0,42);
  add_edge(s,0,2);add_edge(s,0,3);add_edge(s,0,4);add_edge(s,0,5);add_edge(s,1,2);add_edge(s,1,3);add_edge(s,1,4);add_edge(s,1,5);
  add_edge(s,2,3);add_edge(s,3,4);add_edge(s,4,5);add_edge(s,5,2);
  add_face(s,0,3,2);add_face(s,0,4,3);add_face(s,0,5,4);add_face(s,0,2,5);
  add_face(s,1,2,3);add_face(s,1,3,4);add_face(s,1,4,5);add_face(s,1,5,2);
 }else if(kind==4u){
  static const int ico[12][3]={{0,32,52},{0,-32,52},{0,32,-52},{0,-32,-52},
   {32,52,0},{-32,52,0},{32,-52,0},{-32,-52,0},{52,0,32},{-52,0,32},{52,0,-32},{-52,0,-32}};
  static const unsigned char faces[20][3]={{0,1,8},{0,8,4},{0,4,5},{0,5,9},{0,9,1},
   {1,9,7},{1,7,6},{1,6,8},{8,6,10},{8,10,4},{4,10,2},{4,2,5},{5,2,11},{5,11,9},
   {9,11,7},{3,6,7},{3,7,11},{3,11,2},{3,2,10},{3,10,6}};
  s->mesh.vertex_count=12;
  for(unsigned int i=0;i<12u;++i)set_vertex(s,i,ico[i][0],ico[i][1],ico[i][2]);
  for(unsigned int i=0;i<20u;++i){
   unsigned int a=faces[i][0],b=faces[i][1],c=faces[i][2];
   add_face(s,a,b,c);add_edge(s,a,b);add_edge(s,b,c);add_edge(s,c,a);
  }
 }else if(kind==3u){
  static const int rx[8]={0,28,40,28,0,-28,-40,-28},rz[8]={40,28,0,-28,-40,-28,0,28};
  s->mesh.vertex_count=16;for(unsigned int i=0;i<8;++i){set_vertex(s,i,rx[i],-38,rz[i]);set_vertex(s,i+8,rx[i],38,rz[i]);}
  for(unsigned int i=0;i<8;++i){unsigned int n=(i+1u)&7u;add_edge(s,i,n);add_edge(s,i+8,n+8);add_edge(s,i,i+8);add_face(s,i,n,n+8);add_face(s,i,n+8,i+8);}
  for(unsigned int i=1;i<7;++i){add_face(s,8,8+i,8+i+1);add_face(s,0,i+1,i);}
 }else if(kind==5u){
  s->mesh.vertex_count=4u;
  set_vertex(s,0,-48,0,-48);set_vertex(s,1,48,0,-48);set_vertex(s,2,48,0,48);set_vertex(s,3,-48,0,48);
  add_edge(s,0,1);add_edge(s,1,2);add_edge(s,2,3);add_edge(s,3,0);
  add_face(s,0,1,2);add_face(s,0,2,3);
 }else if(kind==6u){
  static const int cx[8]={0,28,40,28,0,-28,-40,-28},cz[8]={40,28,0,-28,-40,-28,0,28};
  s->mesh.vertex_count=9u;
  for(unsigned int i=0;i<8u;++i)set_vertex(s,i,cx[i],-38,cz[i]);
  set_vertex(s,8,0,48,0);
  for(unsigned int i=0;i<8u;++i){unsigned int next=(i+1u)&7u;add_edge(s,i,next);add_edge(s,i,8u);add_face(s,i,next,8u);}
  for(unsigned int i=1;i<7u;++i)add_face(s,0,i+1u,i);
 }else{
  static const int ox[8]={0,34,48,34,0,-34,-48,-34},oz[8]={48,34,0,-34,-48,-34,0,34};
  static const int ix[8]={0,17,24,17,0,-17,-24,-17},iz[8]={24,17,0,-17,-24,-17,0,17};
  s->mesh.vertex_count=16u;
  for(unsigned int i=0;i<8u;++i){set_vertex(s,i,ox[i],0,oz[i]);set_vertex(s,i+8u,ix[i],0,iz[i]);}
  for(unsigned int i=0;i<8u;++i){unsigned int next=(i+1u)&7u;add_edge(s,i,next);add_edge(s,i+8u,next+8u);add_edge(s,i,i+8u);add_face(s,i,next,next+8u);add_face(s,i,next+8u,i+8u);}
 }
}
static void set_gl_state(ModelState* s){
 int cx=s->preview?s->camera_x:0,cy=s->preview?s->camera_y:0,cz=s->preview?s->camera_z:-210;
 int yaw=s->preview?s->camera_yaw*360/64:0,pitch=s->preview?s->camera_pitch*360/64:0;
 kixglSetCamera(&s->gl,cx,cy,cz,yaw,pitch);kixglSetZoom(&s->gl,s->zoom);
 kixglEnableLighting(&s->gl,s->light_enabled);kixglSetAmbient(&s->gl,s->ambient);
 if(s->light_type)kixglSetPointLight(&s->gl,s->light_x,s->light_y,s->light_z,s->light_intensity,s->light_radius);
 else kixglSetDirectionalLight(&s->gl,s->light_x,s->light_y,s->light_z,s->light_intensity);
 glLoadIdentity(&s->gl);glRotatef(&s->gl,s->angle_x*360/64,1,0,0);
 glRotatef(&s->gl,s->angle_y*360/64,0,1,0);glRotatef(&s->gl,s->angle_z*360/64,0,0,1);
}
static void put_pixel(KixGLContext* gl,int x,int y,unsigned char r,unsigned char g,unsigned char b){
 unsigned int at;if(x<0||x>=VIEW_W||y<0||y>=VIEW_H)return;at=((unsigned int)y*VIEW_W+(unsigned int)x)*3u;
 gl->color[at]=r;gl->color[at+1u]=g;gl->color[at+2u]=b;
}
static void fill_rect(KixGLContext* gl,int x,int y,int w,int h,unsigned char r,unsigned char g,unsigned char b){for(int yy=y;yy<y+h;++yy)for(int xx=x;xx<x+w;++xx)put_pixel(gl,xx,yy,r,g,b);}
static void blend_pixel(KixGLContext* gl,int x,int y,unsigned char r,unsigned char g,unsigned char b,unsigned int alpha){
  if(x<0||x>=VIEW_W||y<0||y>=VIEW_H||!alpha)return;
  unsigned int at=((unsigned int)y*VIEW_W+(unsigned int)x)*3u,inv=255u-alpha;
  gl->color[at]=(unsigned char)(((unsigned int)gl->color[at]*inv+(unsigned int)r*alpha)/255u);
  gl->color[at+1u]=(unsigned char)(((unsigned int)gl->color[at+1u]*inv+(unsigned int)g*alpha)/255u);
  gl->color[at+2u]=(unsigned char)(((unsigned int)gl->color[at+2u]*inv+(unsigned int)b*alpha)/255u);
}
static void draw_line(KixGLContext* gl,int x0,int y0,int x1,int y1,unsigned char r,unsigned char g,unsigned char b){
  int dx=absolute(x1-x0),dy=absolute(y1-y0),steep=dy>dx;
  if(steep){int t=x0;x0=y0;y0=t;t=x1;x1=y1;y1=t;dx=absolute(x1-x0);dy=absolute(y1-y0);}
  if(x0>x1){int t=x0;x0=x1;x1=t;t=y0;y0=y1;y1=t;}
  if(!dx){if(steep)put_pixel(gl,y0,x0,r,g,b);else put_pixel(gl,x0,y0,r,g,b);return;}
  const int delta=y1-y0;
  for(int x=x0;x<=x1;++x){
   const int fixed=y0*256+(delta*(x-x0)*256)/dx;
   int y=fixed/256,frac=fixed-y*256;
   if(frac<0){--y;frac+=256;}
   if(steep){blend_pixel(gl,y,x,r,g,b,255u-(unsigned int)frac);if(frac)blend_pixel(gl,y+1,x,r,g,b,(unsigned int)frac);}
   else{blend_pixel(gl,x,y,r,g,b,255u-(unsigned int)frac);if(frac)blend_pixel(gl,x,y+1,r,g,b,(unsigned int)frac);}
  }
}
static int glyph(char c){if(c>='A'&&c<='Z')return c-'A';if(c>='0'&&c<='9')return 26+c-'0';return -1;}
static void draw_text(KixGLContext* gl,int x,int y,const char* str,unsigned char r,unsigned char g,unsigned char b){
 while(*str&&x<VIEW_W-4){int id=glyph(*str);if(id>=0)for(unsigned int row=0;row<5;++row)for(unsigned int col=0;col<3;++col)if(font[id][row]&(1u<<(2u-col)))put_pixel(gl,x+(int)col,y+(int)row,r,g,b);x+=4;++str;}
}
static void draw_number(KixGLContext* gl,int x,int y,unsigned int value,unsigned char r,unsigned char g,unsigned char b){
 char digits[10];unsigned int n=0;do{digits[n++]=(char)('0'+value%10u);value/=10u;}while(value&&n<sizeof(digits));
 while(n){int id=glyph(digits[--n]);for(unsigned int row=0;row<5;++row)for(unsigned int col=0;col<3;++col)if(font[id][row]&(1u<<(2u-col)))put_pixel(gl,x+(int)col,y+(int)row,r,g,b);x+=4;}
}
static void draw_overlay(ModelState* s){
 KixGLContext* gl=&s->gl;int sx,sy,depth;
 if(s->show_grid)for(int x=0;x<VIEW_W;x+=20)for(int y=20;y<VIEW_H-38;y+=20)put_pixel(gl,x,y,20,41,60);
 if(s->show_axes){draw_line(gl,160,20,160,VIEW_H-40,38,82,116);draw_line(gl,0,120,VIEW_W-1,120,38,82,116);}
 if(s->show_wire)for(unsigned int i=0;i<s->mesh.edge_count;++i){
  unsigned int a=s->mesh.edge[i][0],b=s->mesh.edge[i][1];int ax=0,ay=0,az=0,bx=0,by=0,bz=0;
  if(!kixglProjectPoint(gl,s->mesh.vertex[a][0],s->mesh.vertex[a][1],s->mesh.vertex[a][2],&ax,&ay,&az))continue;
  if(!kixglProjectPoint(gl,s->mesh.vertex[b][0],s->mesh.vertex[b][1],s->mesh.vertex[b][2],&bx,&by,&bz))continue;
  draw_line(gl,ax,ay,bx,by,76,190,229);
 }
 for(unsigned int i=0;i<s->mesh.vertex_count;++i){
  int x=0,y=0,z=0;
  if(!kixglProjectPoint(gl,s->mesh.vertex[i][0],s->mesh.vertex[i][1],s->mesh.vertex[i][2],&x,&y,&z))continue;
  const unsigned char* c=palette[s->mesh.vertex_color[i]];
  fill_rect(gl,x-2,y-2,5,5,i==s->mesh.selected?255:c[0],i==s->mesh.selected?226:c[1],i==s->mesh.selected?90:c[2]);
 }
 if(s->light_type)kixgl_project_world(gl,s->light_x,s->light_y,s->light_z,&sx,&sy,&depth);
 else kixgl_project_world(gl,s->light_x/3,s->light_y/3,s->light_z/3,&sx,&sy,&depth);
 draw_line(gl,sx-6,sy,sx+6,sy,255,210,86);draw_line(gl,sx,sy-6,sx,sy+6,255,210,86);
 fill_rect(gl,0,0,VIEW_W,17,7,24,42);fill_rect(gl,0,VIEW_H-34,VIEW_W,34,7,22,38);
 draw_text(gl,7,6,"KIX MESH STUDIO KIXGL",130,220,255);
 draw_text(gl,7,22,s->mesh.kind==0?"CUBE":(s->mesh.kind==1?"PYRAMID":(s->mesh.kind==2?"OCTAHEDRON":(s->mesh.kind==4?"SPHERE":(s->mesh.kind==5?"PLANE":(s->mesh.kind==6?"CONE":(s->mesh.kind==7?"TORUS":"CYLINDER")))))),229,242,255);
 draw_text(gl,100,22,"V",140,195,220);draw_number(gl,108,22,s->mesh.vertex_count,255,226,90);
 draw_text(gl,144,22,"SEL",140,195,220);draw_number(gl,160,22,s->mesh.selected,255,226,90);
 draw_text(gl,205,22,s->preview?"PREVIEW":(s->view_preset==1?"TOP":(s->view_preset==2?"SIDE":"FRONT")),130,220,230);draw_text(gl,265,6,"FPS",150,205,235);draw_number(gl,286,6,(unsigned int)s->fps,255,226,90);
 if(s->light_mode){draw_text(gl,7,VIEW_H-27,"LIGHT EDIT X Y Z + - MOVE",255,211,94);draw_text(gl,7,VIEW_H-19,"T TYPE K ENABLE L EXIT",193,218,240);}
 else if(s->preview){draw_text(gl,7,VIEW_H-27,"WASD MOVE Q E UP DOWN",176,212,234);draw_text(gl,7,VIEW_H-19,"ARROWS LOOK +/- SPEED P EDIT",255,226,92);}
 else{draw_text(gl,7,VIEW_H-27,"1-8 SHAPE ARROWS ROTATE +/- ZOOM",176,212,234);draw_text(gl,7,VIEW_H-19,"F FILL V VIEW 0 HOME B OBJ U/Y UNDO",255,226,92);}
 draw_text(gl,7,VIEW_H-9,s->light_enabled?"LIGHT ON":"LIGHT OFF",s->light_enabled?120:240,s->light_enabled?225:110,160);
 draw_text(gl,86,VIEW_H-9,s->light_type?"POINT":"DIRECTION",150,205,235);draw_text(gl,205,VIEW_H-9,s->snap_enabled?"SNAP ON":"SNAP OFF",150,205,235);
 draw_number(gl,245,VIEW_H-9,(unsigned int)s->light_intensity,255,226,90);
}
static void render(ModelState* s){
 KixGLContext* gl=&s->gl;set_gl_state(s);glClearColor(gl,0.012,0.025,0.045);glClear(gl,GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
 if(s->show_faces)for(unsigned int i=0;i<s->mesh.face_count;++i){
  unsigned int a=s->mesh.face[i][0],b=s->mesh.face[i][1],c=s->mesh.face[i][2];glBegin(gl,GL_TRIANGLES);
  glColor3ub(gl,palette[s->mesh.vertex_color[a]][0],palette[s->mesh.vertex_color[a]][1],palette[s->mesh.vertex_color[a]][2]);
  kixgl_glVertex3i(gl,s->mesh.vertex[a][0],s->mesh.vertex[a][1],s->mesh.vertex[a][2]);
  glColor3ub(gl,palette[s->mesh.vertex_color[b]][0],palette[s->mesh.vertex_color[b]][1],palette[s->mesh.vertex_color[b]][2]);
  kixgl_glVertex3i(gl,s->mesh.vertex[b][0],s->mesh.vertex[b][1],s->mesh.vertex[b][2]);
  glColor3ub(gl,palette[s->mesh.vertex_color[c]][0],palette[s->mesh.vertex_color[c]][1],palette[s->mesh.vertex_color[c]][2]);
  kixgl_glVertex3i(gl,s->mesh.vertex[c][0],s->mesh.vertex[c][1],s->mesh.vertex[c][2]);glEnd(gl);
 }
 draw_overlay(s);(void)glFlush(gl);
}
static unsigned int append_text(char* out,unsigned int n,const char* value){while(*value&&n<3000u)out[n++]=*value++;return n;}
static unsigned int append_number(char* out,unsigned int n,int value){
 char digits[12];unsigned int count=0,mag;if(value<0){if(n<3000u)out[n++]='-';mag=(unsigned int)(-(value+1))+1u;}else mag=(unsigned int)value;
 do{digits[count++]=(char)('0'+mag%10u);mag/=10u;}while(mag&&count<sizeof(digits));while(count&&n<3000u)out[n++]=digits[--count];return n;
}

static int mesh_space(char c){return c==' '||c=='\t'||c=='\r'||c=='\n';}
static int mesh_read_int(const char** cursor,const char* end,int* value){
 const char* p=*cursor;while(p<end&&mesh_space(*p))++p;int sign=1;
 if(p<end&&(*p=='-'||*p=='+')){if(*p=='-')sign=-1;++p;}
 if(p>=end||*p<'0'||*p>'9')return 0;
 unsigned int number=0;
 while(p<end&&*p>='0'&&*p<='9'){
  unsigned int digit=(unsigned int)(*p-'0');
  if(number>214748364u||(number==214748364u&&digit>(sign<0?8u:7u)))return 0;
  number=number*10u+digit;++p;
 }
 *value=sign<0?(number==2147483648u?(-2147483647-1):-(int)number):(int)number;*cursor=p;return 1;
}
static int mesh_expect(const char** cursor,const char* end,const char* word){
 const char* p=*cursor;while(p<end&&mesh_space(*p))++p;unsigned int i=0;
 const unsigned int remaining=(unsigned int)(end-p);
 while(word[i]&&i<remaining&&p[i]==word[i])++i;
 if(word[i]||(i<remaining&&!mesh_space(p[i])))return 0;*cursor=p+i;return 1;
}
static unsigned int nearest_palette(int r,int g,int b){
 unsigned int best=0,best_distance=0xFFFFFFFFu;
 for(unsigned int i=0;i<6u;++i){int dr=r-(int)palette[i][0],dg=g-(int)palette[i][1],db=b-(int)palette[i][2];unsigned int d=(unsigned int)(dr*dr+dg*dg+db*db);if(d<best_distance){best=i;best_distance=d;}}
 return best;
}
static int load_model(const KixProgramAPI* api,ModelState* s){
 unsigned char* data=(unsigned char*)api->alloc(4096u);
 if(!data){api->puts("KIXMESH: load allocation failed.\n");return 0;}
 unsigned int bytes=0;int ok=api->file_read&&api->file_read("MODEL.KXM",data,4095u,&bytes)==0&&bytes>0u&&bytes<4095u;
 if(!ok){api->free(data);api->puts("KIXMESH: MODEL.KXM unavailable or too large.\n");return 0;}
 data[bytes]=0;const char* p=(const char*)data;const char* end=p+bytes;int version=0,value=0;
 Mesh loaded={0};int light[8]={0};
 ok=mesh_expect(&p,end,"KIXMESH")&&mesh_read_int(&p,end,&version)&&version==3;
 if(ok)ok=mesh_expect(&p,end,"LIGHT");
 for(unsigned int i=0;i<8u&&ok;++i)ok=mesh_read_int(&p,end,&light[i]);
 if(ok)ok=mesh_expect(&p,end,"PRIMITIVE")&&mesh_read_int(&p,end,&value)&&value>=0&&value<=7;
 if(ok)loaded.kind=(unsigned int)value;
 if(ok)ok=mesh_expect(&p,end,"VERTICES")&&mesh_read_int(&p,end,&value)&&value>0&&value<=MAX_VERTICES;
 if(ok)loaded.vertex_count=(unsigned int)value;
 for(unsigned int i=0;i<loaded.vertex_count&&ok;++i){
  int x=0,y=0,z=0,r=0,g=0,b=0;
  ok=mesh_read_int(&p,end,&x)&&mesh_read_int(&p,end,&y)&&mesh_read_int(&p,end,&z)&&mesh_read_int(&p,end,&r)&&mesh_read_int(&p,end,&g)&&mesh_read_int(&p,end,&b);
  if(ok&&(x< -1000||x>1000||y< -1000||y>1000||z< -1000||z>1000||r<0||r>255||g<0||g>255||b<0||b>255))ok=0;
  if(ok){loaded.vertex[i][0]=x;loaded.vertex[i][1]=y;loaded.vertex[i][2]=z;loaded.vertex_color[i]=(unsigned char)nearest_palette(r,g,b);}
 }
 if(ok)ok=mesh_expect(&p,end,"EDGES")&&mesh_read_int(&p,end,&value)&&value>=0&&value<=MAX_EDGES;
 if(ok)loaded.edge_count=(unsigned int)value;
 for(unsigned int i=0;i<loaded.edge_count&&ok;++i){
  int a=0,b=0;ok=mesh_read_int(&p,end,&a)&&mesh_read_int(&p,end,&b)&&a>=0&&b>=0&&a<(int)loaded.vertex_count&&b<(int)loaded.vertex_count&&a!=b;
  if(ok){loaded.edge[i][0]=(unsigned char)a;loaded.edge[i][1]=(unsigned char)b;}
 }
 if(ok)ok=mesh_expect(&p,end,"FACES")&&mesh_read_int(&p,end,&value)&&value>=0&&value<=MAX_FACES;
 if(ok)loaded.face_count=(unsigned int)value;
 for(unsigned int i=0;i<loaded.face_count&&ok;++i){
  int a=0,b=0,c=0;ok=mesh_read_int(&p,end,&a)&&mesh_read_int(&p,end,&b)&&mesh_read_int(&p,end,&c)&&a>=0&&b>=0&&c>=0&&a<(int)loaded.vertex_count&&b<(int)loaded.vertex_count&&c<(int)loaded.vertex_count&&a!=b&&b!=c&&a!=c;
  if(ok){loaded.face[i][0]=(unsigned char)a;loaded.face[i][1]=(unsigned char)b;loaded.face[i][2]=(unsigned char)c;}
 }
 while(p<end&&mesh_space(*p))++p;if(p!=end)ok=0;
 if(ok&&(light[0]<0||light[0]>1||light[1]<0||light[1]>1||light[2]<-240||light[2]>240||light[3]<-240||light[3]>240||light[4]<-240||light[4]>240||light[5]<0||light[5]>255||light[6]<1||light[6]>1000||light[7]<0||light[7]>255))ok=0;
 if(ok){record_mesh(s);s->mesh=loaded;s->light_enabled=light[0];s->light_type=light[1];s->light_x=light[2];s->light_y=light[3];s->light_z=light[4];s->light_intensity=light[5];s->light_radius=light[6];s->ambient=light[7];s->preview=0;s->dirty=1;api->puts("KIXMESH_LOAD_PASS\n");}
 else api->puts("KIXMESH: invalid or unsupported MODEL.KXM; current mesh kept.\n");
 api->free(data);return ok;
}

static void save_model(const KixProgramAPI* api,const ModelState* s){
 char* data=(char*)api->alloc(4096u);unsigned int n=0;if(!data){api->puts("KIXMESH: export allocation failed.\n");return;}
 n=append_text(data,n,"KIXMESH 3\nLIGHT ");
 n=append_number(data,n,s->light_enabled);data[n++]=' ';n=append_number(data,n,s->light_type);data[n++]=' ';
 n=append_number(data,n,s->light_x);data[n++]=' ';n=append_number(data,n,s->light_y);data[n++]=' ';
 n=append_number(data,n,s->light_z);data[n++]=' ';n=append_number(data,n,s->light_intensity);data[n++]=' ';
 n=append_number(data,n,s->light_radius);data[n++]=' ';n=append_number(data,n,s->ambient);data[n++]='\n';
 n=append_text(data,n,"PRIMITIVE ");n=append_number(data,n,(int)s->mesh.kind);data[n++]='\n';
 n=append_text(data,n,"VERTICES ");n=append_number(data,n,(int)s->mesh.vertex_count);data[n++]='\n';
 for(unsigned int i=0;i<s->mesh.vertex_count;++i){
  for(unsigned int axis=0;axis<3;++axis){n=append_number(data,n,s->mesh.vertex[i][axis]);data[n++]=' ';}
  n=append_number(data,n,palette[s->mesh.vertex_color[i]][0]);data[n++]=' ';n=append_number(data,n,palette[s->mesh.vertex_color[i]][1]);data[n++]=' ';
  n=append_number(data,n,palette[s->mesh.vertex_color[i]][2]);data[n++]='\n';
 }
 n=append_text(data,n,"EDGES ");n=append_number(data,n,(int)s->mesh.edge_count);data[n++]='\n';
 for(unsigned int i=0;i<s->mesh.edge_count;++i){n=append_number(data,n,s->mesh.edge[i][0]);data[n++]=' ';n=append_number(data,n,s->mesh.edge[i][1]);data[n++]='\n';}
 n=append_text(data,n,"FACES ");n=append_number(data,n,(int)s->mesh.face_count);data[n++]='\n';
 for(unsigned int i=0;i<s->mesh.face_count;++i){n=append_number(data,n,s->mesh.face[i][0]);data[n++]=' ';n=append_number(data,n,s->mesh.face[i][1]);data[n++]=' ';n=append_number(data,n,s->mesh.face[i][2]);data[n++]='\n';}
 if(n>3000u||api->file_write("MODEL.KXM",(const unsigned char*)data,n)!=0)api->puts("KIXMESH: export failed; root .KXM files only.\n");
 else api->puts("KIXMESH_SAVE_PASS\n");api->free(data);
}
static void export_obj(const KixProgramAPI* api,const ModelState* s){
 char* data=(char*)api->alloc(4096u);unsigned int n=0;
 if(!data){api->puts("KIXMESH: OBJ export allocation failed.\n");return;}
 n=append_text(data,n,"# KIX Mesh Studio OBJ export\no KIXMesh\n");
 for(unsigned int i=0;i<s->mesh.vertex_count;++i){
  n=append_text(data,n,"v ");
  n=append_number(data,n,s->mesh.vertex[i][0]);data[n++]=' ';
  n=append_number(data,n,s->mesh.vertex[i][1]);data[n++]=' ';
  n=append_number(data,n,s->mesh.vertex[i][2]);data[n++]='\n';
 }
 for(unsigned int i=0;i<s->mesh.face_count;++i){
  n=append_text(data,n,"f ");
  n=append_number(data,n,(int)s->mesh.face[i][0]+1);data[n++]=' ';
  n=append_number(data,n,(int)s->mesh.face[i][1]+1);data[n++]=' ';
  n=append_number(data,n,(int)s->mesh.face[i][2]+1);data[n++]='\n';
 }
 if(n>3000u||api->file_write("MODEL.OBJ",(const unsigned char*)data,n)!=0)
  api->puts("KIXMESH: OBJ export failed.\n");
 else api->puts("KIXMESH_OBJ_EXPORT_PASS\n");
 api->free(data);
}
static void move_light(ModelState* s,int axis,int delta){int* v=axis==0?&s->light_x:(axis==1?&s->light_y:&s->light_z);*v=clampi(*v+delta,-240,240);}
static void handle_key(const KixProgramAPI* api,ModelState* s,int key,int* done){
  if(key==27){if(s->preview){s->preview=0;api->puts("KIXMESH_EDIT_PASS\n");}else *done=1;return;}
  if(s->preview){
   int yaw=s->camera_yaw*360/64,siny=kixgl_sin_q10(yaw),cosy=kixgl_cos_q10(yaw);
   if(key=='p'||key=='P'){s->preview=0;api->puts("KIXMESH_EDIT_PASS\n");return;}
   if(key==KIX_KEY_LEFT)s->camera_yaw-=2;else if(key==KIX_KEY_RIGHT)s->camera_yaw+=2;
   else if(key==KIX_KEY_UP)s->camera_pitch=clampi(s->camera_pitch+2,-14,14);else if(key==KIX_KEY_DOWN)s->camera_pitch=clampi(s->camera_pitch-2,-14,14);
   else if(key=='w'||key=='W'){s->camera_x+=siny*s->move_speed/1024;s->camera_z+=cosy*s->move_speed/1024;if(!s->camera_moves++)api->puts("KIXMESH_CAMERA_MOVE_PASS\n");}
   else if(key=='s'||key=='S'){s->camera_x-=siny*s->move_speed/1024;s->camera_z-=cosy*s->move_speed/1024;}
   else if(key=='a'||key=='A'){s->camera_x-=cosy*s->move_speed/1024;s->camera_z+=siny*s->move_speed/1024;}
   else if(key=='d'||key=='D'){s->camera_x+=cosy*s->move_speed/1024;s->camera_z-=siny*s->move_speed/1024;}
   else if(key=='q'||key=='Q')s->camera_y+=s->move_speed;else if(key=='e'||key=='E')s->camera_y-=s->move_speed;
   else if(key=='+'||key=='=')s->move_speed=clampi(s->move_speed+1,1,24);else if(key=='-')s->move_speed=clampi(s->move_speed-1,1,24);
   return;
  }
  if(key=='l'||key=='L'){s->light_mode=!s->light_mode;s->drag_light=0;api->puts(s->light_mode?"KIXMESH_LIGHT_MODE_PASS\n":"KIXMESH_LIGHT_MODE_OFF_PASS\n");return;}
  if(key=='t'||key=='T'){s->light_type=!s->light_type;api->puts("KIXMESH_LIGHT_TYPE_PASS\n");return;}
  if(key=='k'||key=='K'){s->light_enabled=!s->light_enabled;api->puts("KIXMESH_LIGHT_TOGGLE_PASS\n");return;}
  if(key=='u'||key=='U'){if(undo_mesh(s))api->puts("KIXMESH_UNDO_PASS\n");return;}
  if(key=='y'||key=='Y'){if(redo_mesh(s))api->puts("KIXMESH_REDO_PASS\n");return;}
  if(key=='o'||key=='O'){(void)load_model(api,s);return;}
  if(key=='n'||key=='N'){s->snap_enabled=!s->snap_enabled;api->puts(s->snap_enabled?"KIXMESH_SNAP_ON_PASS\n":"KIXMESH_SNAP_OFF_PASS\n");return;}
  if(s->light_mode){
   if(key=='x'||key=='X')s->mesh.axis=0;else if(key=='y'||key=='Y')s->mesh.axis=1;else if(key=='z'||key=='Z')s->mesh.axis=2;
   else if(key=='a'||key=='A')move_light(s,(int)s->mesh.axis,-5);else if(key=='d'||key=='D')move_light(s,(int)s->mesh.axis,5);
   else if(key==KIX_KEY_LEFT)move_light(s,0,-5);else if(key==KIX_KEY_RIGHT)move_light(s,0,5);
   else if(key==KIX_KEY_UP)move_light(s,1,5);else if(key==KIX_KEY_DOWN)move_light(s,1,-5);
   else if(key=='q'||key=='Q')move_light(s,2,-5);else if(key=='e'||key=='E')move_light(s,2,5);
   else if(key=='+'||key=='=')s->light_intensity=clampi(s->light_intensity+10,0,255);else if(key=='-')s->light_intensity=clampi(s->light_intensity-10,0,255);
   else if(key=='[')s->ambient=clampi(s->ambient-5,0,255);else if(key==']')s->ambient=clampi(s->ambient+5,0,255);
   return;
  }
  if(key=='p'||key=='P'){s->preview=1;s->camera_x=0;s->camera_y=0;s->camera_z=-210;s->camera_yaw=0;s->camera_pitch=0;s->camera_moves=0;if(!s->move_speed)s->move_speed=5;api->puts("KIXMESH_PREVIEW_PASS\n");return;}
  if(key==KIX_KEY_LEFT)s->angle_y-=2;else if(key==KIX_KEY_RIGHT)s->angle_y+=2;else if(key==KIX_KEY_UP)s->angle_x-=2;else if(key==KIX_KEY_DOWN)s->angle_x+=2;
  else if(key=='q'||key=='Q')s->angle_z-=2;else if(key=='e'||key=='E')s->angle_z+=2;
  else if(key=='+'||key=='=')s->zoom=clampi(s->zoom+10,100,360);else if(key=='-')s->zoom=clampi(s->zoom-10,100,360);
  else if(key>='1'&&key<='8'){record_mesh(s);create_mesh(s,(unsigned int)(key-'1'));if(key=='4')api->puts("KIXMESH_CYLINDER_PASS\n");api->puts("KIXMESH_PRIMITIVE_PASS\n");}
  else if(key==9)s->mesh.selected=(s->mesh.selected+1u)%s->mesh.vertex_count;
  else if(key=='x'||key=='X')s->mesh.axis=0;else if(key=='y'||key=='Y')s->mesh.axis=1;else if(key=='z'||key=='Z')s->mesh.axis=2;
  else if(key=='a'||key=='A'){record_mesh(s);int* v=&s->mesh.vertex[s->mesh.selected][s->mesh.axis];*v=clampi(*v-2,-150,150);if(s->snap_enabled)*v=snap_value(*v);}
  else if(key=='d'||key=='D'){record_mesh(s);int* v=&s->mesh.vertex[s->mesh.selected][s->mesh.axis];*v=clampi(*v+2,-150,150);if(s->snap_enabled)*v=snap_value(*v);}
  else if(key=='w'||key=='W')s->show_wire=!s->show_wire;else if(key=='g'||key=='G')s->show_grid=!s->show_grid;else if(key=='h'||key=='H')s->show_axes=!s->show_axes;
  else if(key=='f'||key=='F'){s->show_faces=!s->show_faces;api->puts(s->show_faces?"KIXMESH_FACES_ON_PASS\n":"KIXMESH_FACES_OFF_PASS\n");}
  else if(key=='v'||key=='V'){
   s->view_preset=(s->view_preset+1)%3;s->angle_x=s->view_preset==1?16:0;
   s->angle_y=s->view_preset==2?16:0;s->angle_z=0;api->puts("KIXMESH_VIEW_PRESET_PASS\n");
  }else if(key=='0'){
   s->angle_x=s->angle_y=s->angle_z=0;s->zoom=250;s->view_preset=0;
   api->puts("KIXMESH_VIEW_RESET_PASS\n");
  }else if(key=='b'||key=='B')export_obj(api,s);
  else if(key=='c'||key=='C'){s->paint_mode=!s->paint_mode;api->puts(s->paint_mode?"KIXMESH_PAINT_MODE_PASS\n":"KIXMESH_EDIT_TOOLS_PASS\n");}
  else if(key=='['||key==']'){if(s->paint_mode)s->paint_color=(s->paint_color+(key=='['?5:1))%6;else{record_mesh(s);for(unsigned int i=0;i<s->mesh.vertex_count;++i)for(unsigned int a=0;a<3u;++a)s->mesh.vertex[i][a]=clampi(s->mesh.vertex[i][a]*(key=='['?95:105)/100,-150,150);}}
  else if(key==' ')s->auto_rotate=!s->auto_rotate;
  else if(key=='r'||key=='R'){record_mesh(s);create_mesh(s,s->mesh.kind);s->angle_x=s->angle_y=s->angle_z=0;s->zoom=250;}
  else if(key=='s'||key=='S')save_model(api,s);
}

static int poll_mouse(const KixProgramAPI* api,ModelState* s){
 unsigned int x=0xFFFFFFFFu,y=0xFFFFFFFFu,buttons=0,previous=(unsigned int)s->mouse_buttons;
 const int old_x=s->mouse_x,old_y=s->mouse_y,old_buttons=s->mouse_buttons;
 if(api->gui_poll_mouse(s->gl.window,&x,&y,&buttons)!=0)return 0;
 int valid=x<VIEW_W&&y<VIEW_H;s->mouse_x=valid?(int)x:-1;s->mouse_y=valid?(int)y:-1;
 if(valid&&(buttons&2u)&&(previous&2u)&&s->last_mouse_x>=0&&s->last_mouse_y>=0){
  int dx=s->mouse_x-s->last_mouse_x,dy=s->mouse_y-s->last_mouse_y;
  if(s->preview){s->camera_yaw+=dx/2;s->camera_pitch=clampi(s->camera_pitch+dy/2,-14,14);}else{s->angle_y+=dx/2;s->angle_x+=dy/2;}
 }
 if(valid&&(buttons&1u)){
  int dx=s->mouse_x-s->last_mouse_x,dy=s->mouse_y-s->last_mouse_y;
  if(!(previous&1u)){
   if(s->light_mode)s->drag_light=1;
   else if(!s->preview){
    int best=-1,best_dist=22*22;set_gl_state(s);
    for(unsigned int i=0;i<s->mesh.vertex_count;++i){
     int px=0,py=0,pz=0;
     if(!kixglProjectPoint(&s->gl,s->mesh.vertex[i][0],s->mesh.vertex[i][1],s->mesh.vertex[i][2],&px,&py,&pz))continue;
     int distance=(px-s->mouse_x)*(px-s->mouse_x)+(py-s->mouse_y)*(py-s->mouse_y);
     if(distance<best_dist){best=(int)i;best_dist=distance;}
    }
    if(best>=0){record_mesh(s);s->mesh.selected=(unsigned int)best;s->drag_vertex=1;if(s->paint_mode)s->mesh.vertex_color[best]=(unsigned char)s->paint_color;}
   }
  }else if(s->light_mode&&s->drag_light){s->light_x=clampi(s->light_x+dx*2,-240,240);s->light_y=clampi(s->light_y-dy*2,-240,240);}
  else if(s->drag_vertex&&!s->preview){
   if(s->paint_mode)s->mesh.vertex_color[s->mesh.selected]=(unsigned char)s->paint_color;
   else{int* v=s->mesh.vertex[s->mesh.selected];if(s->mesh.axis==0)v[0]=clampi(v[0]+dx*2,-150,150);else if(s->mesh.axis==1)v[1]=clampi(v[1]-dy*2,-150,150);else v[2]=clampi(v[2]+dx*2,-150,150);if(s->snap_enabled){v[0]=snap_value(v[0]);v[1]=snap_value(v[1]);v[2]=snap_value(v[2]);}}
  }
 }else{s->drag_vertex=0;s->drag_light=0;}
 s->mouse_buttons=(int)buttons;s->last_mouse_x=s->mouse_x;s->last_mouse_y=s->mouse_y;
 return old_buttons!=(int)buttons||((buttons&3u)&&(old_x!=s->mouse_x||old_y!=s->mouse_y));
}
void _start(const KixProgramAPI* api){
 ModelState* s;int done=0,first=1;
 if(!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||!api->gui_poll_key||!api->gui_poll_mouse||!api->file_write||!api->file_read||!api->sleep)return;
 s=(ModelState*)api->alloc((unsigned int)sizeof(ModelState));if(!s){api->puts("KIXMESH: state allocation failed.\n");return;}
 unsigned char* raw=(unsigned char*)s;for(unsigned int i=0;i<sizeof(*s);++i)raw[i]=0;
 create_mesh(s,0);s->zoom=250;s->show_wire=1;s->show_grid=1;s->show_axes=1;s->show_faces=1;s->view_preset=0;s->move_speed=5;s->dirty=1;
 s->light_enabled=1;s->light_type=1;s->light_x=70;s->light_y=80;s->light_z=110;s->light_intensity=235;s->light_radius=300;s->ambient=45;
 if(!kixglInit(&s->gl,api,"KIX Mesh Studio - KIXGL 3D Editor")){api->puts("KIXMESH: KIXGL framebuffer allocation failed.\n");api->free(s);return;}
 api->puts("KIXMESH_KIXGL_LIGHTING_PASS\n");api->puts("KIXMESH: 8 primitives, antialiased wireframe, face toggle, Front/Top/Side views, OBJ + KXM export, undo/redo, sculpt/paint, snap and lighting.\n");
 {unsigned int mx=0,my=0,buttons=0;if(api->gui_poll_mouse(s->gl.window,&mx,&my,&buttons)==0)api->puts("KIXMESH_MOUSE_API_PASS\n");}
 unsigned int last_frame_tick=api->get_ticks?api->get_ticks():0u,last_rotate_tick=last_frame_tick;
 while(!done){int key,changed=0;while((key=api->gui_poll_key(s->gl.window))!=-1){handle_key(api,s,key,&done);changed=1;}if(done)break;if(poll_mouse(api,s))changed=1;
  unsigned int now=api->get_ticks?api->get_ticks():last_frame_tick+3u;
  if(s->auto_rotate&&!s->preview&&(unsigned int)(now-last_rotate_tick)>=3u){s->angle_y=(s->angle_y+1)&63;s->angle_x=(s->angle_x+1)&63;last_rotate_tick=now;changed=1;}
  if(changed)s->dirty=1;
  if(s->dirty&&(first||(unsigned int)(now-last_frame_tick)>=3u)){render(s);s->dirty=0;last_frame_tick=now;if(first){api->puts("KIXMESH_FRAME_PASS\n");first=0;}}
  api->sleep(1u);
 }
 kixglShutdown(&s->gl);api->puts("KIXMESH_DONE\n");api->free(s);
}
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
