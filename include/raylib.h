#ifndef KIX_RAYLIB_H
#define KIX_RAYLIB_H
/* KIXRaylib Lite: a small raylib-style API backed by KIXGL software rendering.
   It is not the upstream raylib library or ABI. Coordinates are integer world units. */
#include "kixgl.h"
typedef struct Vector3 { int x,y,z; } Vector3;
typedef struct Color { unsigned char r,g,b,a; } Color;
typedef struct KixRaylibWindow { KixGLContext gl; int should_close; } KixRaylibWindow;

static inline Color KixColor(unsigned char r,unsigned char g,unsigned char b){
 Color c={r,g,b,255u};
 return c;
}
static inline int InitWindow(KixRaylibWindow* w,const KixProgramAPI* api,const char* title,int width,int height){
 (void)width;
 (void)height;
 if(!w)return 0;
 w->should_close=0;
 return kixglInit(&w->gl,api,title);
}
static inline void CloseWindow(KixRaylibWindow* w){
 if(w&&w->gl.ready)kixglShutdown(&w->gl);
}
static inline int WindowShouldClose(const KixRaylibWindow* w){
 return !w||w->should_close;
}
static inline int PollInput(KixRaylibWindow* w){
 int key;
 if(!w||!w->gl.ready)return -1;
 key=w->gl.api->gui_poll_key(w->gl.window);
 if(key==27)w->should_close=1;
 return key;
}
static inline void BeginDrawing(KixRaylibWindow* w,Color clear){
 if(!w||!w->gl.ready)return;
 kixgl_glClearColor(&w->gl,clear.r,clear.g,clear.b);
 kixgl_glClear(&w->gl,GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
}
static inline void DrawTriangle3D(KixRaylibWindow* w,Vector3 a,Vector3 b,Vector3 c,Color color){
 if(!w||!w->gl.ready)return;
 kixgl_glBegin(&w->gl,GL_TRIANGLES);
 kixgl_glColor3ub(&w->gl,color.r,color.g,color.b);
 kixgl_glVertex3i(&w->gl,a.x,a.y,a.z);
 kixgl_glVertex3i(&w->gl,b.x,b.y,b.z);
 kixgl_glVertex3i(&w->gl,c.x,c.y,c.z);
 kixgl_glEnd(&w->gl);
}
static inline void DrawCube(KixRaylibWindow* w,Vector3 center,Vector3 size,Color color){
 static const signed char v[8][3]={
  {-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},
  {-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1}
 };
 static const unsigned char t[12][3]={
  {0,2,1},{0,3,2},{4,5,6},{4,6,7},{0,1,5},{0,5,4},
  {3,7,6},{3,6,2},{0,4,7},{0,7,3},{1,2,6},{1,6,5}
 };
 unsigned int i;
 if(!w||!w->gl.ready)return;
 for(i=0;i<12u;++i){
  Vector3 a={
   center.x+v[t[i][0]][0]*size.x/2,
   center.y+v[t[i][0]][1]*size.y/2,
   center.z+v[t[i][0]][2]*size.z/2
  };
  Vector3 b={
   center.x+v[t[i][1]][0]*size.x/2,
   center.y+v[t[i][1]][1]*size.y/2,
   center.z+v[t[i][1]][2]*size.z/2
  };
  Vector3 c={
   center.x+v[t[i][2]][0]*size.x/2,
   center.y+v[t[i][2]][1]*size.y/2,
   center.z+v[t[i][2]][2]*size.z/2
  };
  DrawTriangle3D(w,a,b,c,color);
 }
}
static inline int EndDrawing(KixRaylibWindow* w){
 if(!w||!w->gl.ready)return 0;
 return kixgl_glFlush(&w->gl);
}
#endif
