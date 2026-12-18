#ifndef KIX_RAYLIB_H
#define KIX_RAYLIB_H
/* KIXRaylib Lite: a bounded raylib-style helper layer over KIXGL software rendering.
   It is not the upstream raylib ABI. All geometry is integer/fixed-point. */
#include "kixgl.h"
#include "kixgl_world.h"
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif

typedef struct Vector2 { int x,y; } Vector2;
typedef struct Vector3 { int x,y,z; } Vector3;
typedef struct Color { unsigned char r,g,b,a; } Color;
typedef struct Ray { Vector3 position,direction; } Ray;
/* KIXGL camera rotations are explicit to keep the freestanding API math-light. */
typedef struct KixCamera3D {
 Vector3 position;
 int yaw,pitch,zoom;
} KixCamera3D;
typedef struct BoundingBox { Vector3 min,max; } BoundingBox;
typedef struct RayCollision {
 int hit,distance;
 Vector3 point,normal;
} RayCollision;
typedef struct KixRaylibWindow {
 KixGLContext gl;
 int should_close;
} KixRaylibWindow;

static inline int KixRayVectorValid(Vector3 v){
 return v.x>=-100000&&v.x<=100000&&v.y>=-100000&&v.y<=100000&&v.z>=-100000&&v.z<=100000;
}
static inline int KixRaySizeValid(Vector3 size){
 return size.x>0&&size.x<=2048&&size.y>0&&size.y<=2048&&size.z>0&&size.z<=2048;
}
static inline Color KixColor(unsigned char r,unsigned char g,unsigned char b){
 Color c={r,g,b,255u};return c;
}
static inline int InitWindow(KixRaylibWindow* w,const KixProgramAPI* api,const char* title,int width,int height){
 (void)width;(void)height;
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
static inline void SetCamera3D(KixRaylibWindow* w,KixCamera3D camera){
 if(!w||!w->gl.ready||!KixRayVectorValid(camera.position))return;
 int yaw=camera.yaw%360;
 kixglSetCamera(&w->gl,camera.position.x,camera.position.y,camera.position.z,
                yaw,camera.pitch);
 kixglSetZoom(&w->gl,camera.zoom);
}
static inline void BeginDrawing(KixRaylibWindow* w,Color clear){
 if(!w||!w->gl.ready)return;
 kixgl_glClearColor(&w->gl,clear.r,clear.g,clear.b);
 kixgl_glClear(&w->gl,GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
}
static inline void ClearBackground(KixRaylibWindow* w,Color clear){
 BeginDrawing(w,clear);
}
static inline void DrawTriangle3D(KixRaylibWindow* w,Vector3 a,Vector3 b,Vector3 c,Color color){
 if(!w||!w->gl.ready||!KixRayVectorValid(a)||!KixRayVectorValid(b)||!KixRayVectorValid(c))return;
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
 if(!w||!w->gl.ready||!KixRayVectorValid(center)||!KixRaySizeValid(size))return;
 for(i=0;i<12u;++i){
  Vector3 a={center.x+v[t[i][0]][0]*size.x/2,center.y+v[t[i][0]][1]*size.y/2,center.z+v[t[i][0]][2]*size.z/2};
  Vector3 b={center.x+v[t[i][1]][0]*size.x/2,center.y+v[t[i][1]][1]*size.y/2,center.z+v[t[i][1]][2]*size.z/2};
  Vector3 c={center.x+v[t[i][2]][0]*size.x/2,center.y+v[t[i][2]][1]*size.y/2,center.z+v[t[i][2]][2]*size.z/2};
  DrawTriangle3D(w,a,b,c,color);
 }
}
static inline void DrawCubeV(KixRaylibWindow* w,Vector3 center,Vector3 size,Color color){
 DrawCube(w,center,size,color);
}
static inline void DrawPlane(KixRaylibWindow* w,Vector3 center,Vector2 size,Color color){
 if(!w||!w->gl.ready||!KixRayVectorValid(center)||size.x<=0||size.y<=0||size.x>2048||size.y>2048)return;
 Vector3 a={center.x-size.x/2,center.y,center.z-size.y/2};
 Vector3 b={center.x+size.x/2,center.y,center.z-size.y/2};
 Vector3 c={center.x+size.x/2,center.y,center.z+size.y/2};
 Vector3 d={center.x-size.x/2,center.y,center.z+size.y/2};
 DrawTriangle3D(w,a,c,b,color);
 DrawTriangle3D(w,a,d,c,color);
}
static inline Vector3 kixray_sphere_point(Vector3 center,int radius,int latitude,int longitude){
 const int cy=kixgl_sin_q10(latitude),cr=kixgl_cos_q10(latitude);
 const int sx=kixgl_sin_q10(longitude),cx=kixgl_cos_q10(longitude);
 Vector3 p={
  center.x+(radius*cr*cx)/1048576,
  center.y+(radius*cy)/1024,
  center.z+(radius*cr*sx)/1048576
 };
 return p;
}
/* Six latitude bands x eight longitude slices: intentionally low-poly for old CPUs. */
static inline void DrawSphere(KixRaylibWindow* w,Vector3 center,int radius,Color color){
 if(!w||!w->gl.ready||!KixRayVectorValid(center)||radius<=0||radius>512)return;
 for(int lat=-90;lat<90;lat+=30){
  for(int lon=0;lon<360;lon+=45){
   Vector3 a=kixray_sphere_point(center,radius,lat,lon);
   Vector3 b=kixray_sphere_point(center,radius,lat,lon+45);
   Vector3 c=kixray_sphere_point(center,radius,lat+30,lon+45);
   Vector3 d=kixray_sphere_point(center,radius,lat+30,lon);
   DrawTriangle3D(w,a,d,c,color);
   DrawTriangle3D(w,a,c,b,color);
  }
 }
}
static inline int CheckCollisionBoxes(BoundingBox a,BoundingBox b){
 KixGLAABB aa={{a.min.x,a.min.y,a.min.z},{a.max.x,a.max.y,a.max.z}};
 KixGLAABB bb={{b.min.x,b.min.y,b.min.z},{b.max.x,b.max.y,b.max.z}};
 return kixgl_aabb_overlaps(&aa,&bb);
}
/* Ray.direction uses KIXGL Q10 units (1024 = one unit). */
static inline RayCollision GetRayCollisionBox(Ray ray,BoundingBox box){
 KixGLRay input={{ray.position.x,ray.position.y,ray.position.z},
                 {ray.direction.x,ray.direction.y,ray.direction.z}};
 KixGLAABB bounds={{box.min.x,box.min.y,box.min.z},{box.max.x,box.max.y,box.max.z}};
 KixGLRayHit hit={};RayCollision result={};
 if(!kixgl_ray_aabb(&input,&bounds,&hit))return result;
 result.hit=1;result.distance=hit.distance;
 result.normal.x=hit.normal_x;result.normal.y=hit.normal_y;result.normal.z=hit.normal_z;
 result.point.x=ray.position.x+(ray.direction.x*hit.distance)/1024;
 result.point.y=ray.position.y+(ray.direction.y*hit.distance)/1024;
 result.point.z=ray.position.z+(ray.direction.z*hit.distance)/1024;
 return result;
}
static inline int SetTextureRGB24(KixRaylibWindow* w,const unsigned char* pixels,
                                  unsigned int width,unsigned int height,int repeat){
 return w&&w->gl.ready?kixglBindTextureRGB24(&w->gl,pixels,width,height,repeat):0;
}
static inline void UnsetTexture(KixRaylibWindow* w){
 if(w&&w->gl.ready)kixglUnbindTexture(&w->gl);
}
static inline int EndDrawing(KixRaylibWindow* w){
 if(!w||!w->gl.ready)return 0;
 return kixgl_glFlush(&w->gl);
}
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#endif
