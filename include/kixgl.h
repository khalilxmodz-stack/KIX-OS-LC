#ifndef KIXGL_SOFTWARE_HPP
#define KIXGL_SOFTWARE_HPP
#include "kix_program.h"
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#define GL_COLOR_BUFFER_BIT 0x00004000u
#define GL_DEPTH_BUFFER_BIT 0x00000100u
#define GL_TRIANGLES 0x0004u
#define GL_POLYGON 0x0009u
#define GL_DEPTH_TEST 0x0B71u
#define KIXGL_MAX_WIDTH 320
#define KIXGL_MAX_HEIGHT 240
typedef struct KixGLVertex{int x,y,z,world_x,world_y,world_z,r,g,b,u,v,inv_z,u_over_z,v_over_z;}KixGLVertex;
typedef struct KixGLContext{
 const KixProgramAPI* api;unsigned char* color;int* depth;unsigned int window;
 int width,height,mode,vertex_count,rotation_x,rotation_y,rotation_z;
 int camera_x,camera_y,camera_z,camera_yaw,camera_pitch,zoom;
 int light_enabled,light_type,light_x,light_y,light_z,light_intensity,light_radius,ambient;
 int red,green,blue,clear_red,clear_green,clear_blue;KixGLVertex vertices[16];
 const unsigned char* texture_pixels;unsigned int texture_width,texture_height;int texture_enabled,texture_repeat,texture_u,texture_v;
 int ready,depth_test,frames;
 int cache_valid,cache_rotation_x,cache_rotation_y,cache_rotation_z,cache_camera_yaw,cache_camera_pitch;
 int cache_sin_x,cache_cos_x,cache_sin_y,cache_cos_y,cache_sin_z,cache_cos_z;
 int cache_sin_yaw,cache_cos_yaw,cache_sin_pitch,cache_cos_pitch;
 int texture_perspective,backface_culling;
}KixGLContext;
static inline int kixgl_sin_q10(int d){
 int a=d%360;if(a<0)a+=360;int sign=1;if(a>180){a-=180;sign=-1;}if(a>90)a=180-a;
 int p=a*(180-a),den=5*180*180-4*p;return den?sign*(16*p*1024/den):0;
}
static inline int kixgl_cos_q10(int d){return kixgl_sin_q10(d+90);}
static inline int kixgl_min(int a,int b){return a<b?a:b;}
static inline int kixgl_max(int a,int b){return a>b?a:b;}
static inline int kixgl_clamp(int v,int lo,int hi){return v<lo?lo:(v>hi?hi:v);}
static inline int kixgl_abs(int v){return v<0?-v:v;}
static inline int kixgl_max3(int a,int b,int c){return kixgl_max(kixgl_abs(a),kixgl_max(kixgl_abs(b),kixgl_abs(c)));}
static inline int kixgl_edge(const KixGLVertex* a,const KixGLVertex* b,int x,int y){return(x-a->x)*(b->y-a->y)-(y-a->y)*(b->x-a->x);}
static inline void kixgl_update_transform_cache(KixGLContext* c){
 if(!c)return;
 if(!c->cache_valid||c->cache_rotation_x!=c->rotation_x||c->cache_rotation_y!=c->rotation_y||
    c->cache_rotation_z!=c->rotation_z||c->cache_camera_yaw!=c->camera_yaw||
    c->cache_camera_pitch!=c->camera_pitch){
  c->cache_sin_x=kixgl_sin_q10(c->rotation_x);c->cache_cos_x=kixgl_cos_q10(c->rotation_x);
  c->cache_sin_y=kixgl_sin_q10(c->rotation_y);c->cache_cos_y=kixgl_cos_q10(c->rotation_y);
  c->cache_sin_z=kixgl_sin_q10(c->rotation_z);c->cache_cos_z=kixgl_cos_q10(c->rotation_z);
  c->cache_sin_yaw=kixgl_sin_q10(c->camera_yaw);c->cache_cos_yaw=kixgl_cos_q10(c->camera_yaw);
  c->cache_sin_pitch=kixgl_sin_q10(c->camera_pitch);c->cache_cos_pitch=kixgl_cos_q10(c->camera_pitch);
  c->cache_rotation_x=c->rotation_x;c->cache_rotation_y=c->rotation_y;c->cache_rotation_z=c->rotation_z;
  c->cache_camera_yaw=c->camera_yaw;c->cache_camera_pitch=c->camera_pitch;c->cache_valid=1;
 }
}
static inline void kixgl_transform_model(const KixGLContext* c,int x,int y,int z,int* ox,int* oy,int* oz){
 int sx=c->cache_sin_x,cx=c->cache_cos_x;
 int sy=c->cache_sin_y,cy=c->cache_cos_y;
 int sz=c->cache_sin_z,cz=c->cache_cos_z;
 int y1=(y*cx-z*sx)/1024,z1=(y*sx+z*cx)/1024;
 int x2=(x*cy+z1*sy)/1024,z2=(-x*sy+z1*cy)/1024;
 *ox=(x2*cz-y1*sz)/1024;*oy=(x2*sz+y1*cz)/1024;*oz=z2;
}
static inline void kixgl_project_world(const KixGLContext* c,int wx,int wy,int wz,int* sx,int* sy,int* depth){
 int dx=wx-c->camera_x,dy=wy-c->camera_y,dz=wz-c->camera_z;
 int ys=c->cache_sin_yaw,yc=c->cache_cos_yaw;
 int ps=c->cache_sin_pitch,pc=c->cache_cos_pitch;
 int side=(dx*yc-dz*ys)/1024,forward=(dx*ys+dz*yc)/1024;
 int vertical=(dy*pc-forward*ps)/1024,cz=(dy*ps+forward*pc)/1024;
 if(cz<24)cz=24;*sx=c->width/2+side*c->zoom/cz;*sy=c->height/2-vertical*c->zoom/cz;*depth=cz;
}
static inline int kixglProjectPoint(KixGLContext* c,int x,int y,int z,int* sx,int* sy,int* depth){
 int wx,wy,wz;if(!c||!sx||!sy||!depth||!c->width||!c->height)return 0;
 kixgl_update_transform_cache(c);kixgl_transform_model(c,x,y,z,&wx,&wy,&wz);
 kixgl_project_world(c,wx,wy,wz,sx,sy,depth);return 1;
}
static inline int kixgl_light_factor(const KixGLContext* c,const KixGLVertex* a,const KixGLVertex* b,const KixGLVertex* d){
 int ux=b->world_x-a->world_x,uy=b->world_y-a->world_y,uz=b->world_z-a->world_z;
 int vx=d->world_x-a->world_x,vy=d->world_y-a->world_y,vz=d->world_z-a->world_z;
 int nx=uy*vz-uz*vy,ny=uz*vx-ux*vz,nz=ux*vy-uy*vx;
 int ns=kixgl_max3(nx,ny,nz),lx,ly,lz,attenuation=255;
 if(!c->light_enabled)return 255;if(!ns)return c->ambient;
 if(c->light_type==1){
  int cx=(a->world_x+b->world_x+d->world_x)/3,cy=(a->world_y+b->world_y+d->world_y)/3,cz=(a->world_z+b->world_z+d->world_z)/3;
  int radius=c->light_radius>0?c->light_radius:1,distance;
  lx=c->light_x-cx;ly=c->light_y-cy;lz=c->light_z-cz;distance=kixgl_max3(lx,ly,lz);
  attenuation=distance>=radius?0:(radius-distance)*255/radius;
 }else{lx=c->light_x;ly=c->light_y;lz=c->light_z;}
 {
  int ls=kixgl_max3(lx,ly,lz),diffuse=0;
  if(ls){
   int n0=nx*256/ns,n1=ny*256/ns,n2=nz*256/ns,l0=lx*256/ls,l1=ly*256/ls,l2=lz*256/ls;
   int dot=(n0*l0+n1*l1+n2*l2)/(3*256);if(dot>0)diffuse=kixgl_clamp(dot,0,255);
  }
  diffuse=diffuse*kixgl_clamp(c->light_intensity,0,255)/255;diffuse=diffuse*attenuation/255;
  return kixgl_clamp(c->ambient,0,255)+(255-kixgl_clamp(c->ambient,0,255))*diffuse/255;
 }
}
static inline void kixgl_raster_triangle(KixGLContext* c,const KixGLVertex* a,const KixGLVertex* b,const KixGLVertex* d){
 int area=kixgl_edge(a,b,d->x,d->y),minx,maxx,miny,maxy,x,y;
 int row0,row1,row2,step0x,step1x,step2x,step0y,step1y,step2y;
 if(!area||(c->backface_culling&&area<=0))return;
 minx=kixgl_max(0,kixgl_min(a->x,kixgl_min(b->x,d->x)));maxx=kixgl_min(c->width-1,kixgl_max(a->x,kixgl_max(b->x,d->x)));
 miny=kixgl_max(0,kixgl_min(a->y,kixgl_min(b->y,d->y)));maxy=kixgl_min(c->height-1,kixgl_max(a->y,kixgl_max(b->y,d->y)));
 if(minx>maxx||miny>maxy)return;
 row0=kixgl_edge(b,d,minx,miny);row1=kixgl_edge(d,a,minx,miny);row2=kixgl_edge(a,b,minx,miny);
 step0x=d->y-b->y;step1x=a->y-d->y;step2x=b->y-a->y;
 step0y=b->x-d->x;step1y=d->x-a->x;step2y=a->x-b->x;
 for(y=miny;y<=maxy;++y){
  int w0=row0,w1=row1,w2=row2;
  for(x=minx;x<=maxx;++x){
   int z,red,green,blue;unsigned int at,index;
   if((area>0&&w0>=0&&w1>=0&&w2>=0)||(area<0&&w0<=0&&w1<=0&&w2<=0)){
    z=(w0*a->z+w1*b->z+w2*d->z)/area;
    index=(unsigned int)y*(unsigned int)c->width+(unsigned int)x;
    if(!c->depth_test||z<c->depth[index]){
     c->depth[index]=z;
     red=(w0*a->r+w1*b->r+w2*d->r)/area;
     green=(w0*a->g+w1*b->g+w2*d->g)/area;
     blue=(w0*a->b+w1*b->b+w2*d->b)/area;
     if(c->texture_enabled&&c->texture_pixels&&c->texture_width&&c->texture_height){
      int q0=(w0*256)/area,q1=(w1*256)/area,q2=(w2*256)/area;
      int u,v;
      if(c->texture_perspective){
       int iz=(q0*a->inv_z+q1*b->inv_z+q2*d->inv_z)/256;
       int uoz=(q0*a->u_over_z+q1*b->u_over_z+q2*d->u_over_z)/256;
       int voz=(q0*a->v_over_z+q1*b->v_over_z+q2*d->v_over_z)/256;
       u=iz>0?(uoz*256)/iz:0;v=iz>0?(voz*256)/iz:0;
      }else{u=(q0*a->u+q1*b->u+q2*d->u)/256;v=(q0*a->v+q1*b->v+q2*d->v)/256;}
      int tx,ty;unsigned int ti;
      if(c->texture_repeat){u%=65536;v%=65536;if(u<0)u+=65536;if(v<0)v+=65536;}
      else{u=kixgl_clamp(u,0,65535);v=kixgl_clamp(v,0,65535);}
      tx=(u*(int)c->texture_width)>>16;ty=(v*(int)c->texture_height)>>16;
      if(tx>=(int)c->texture_width)tx=(int)c->texture_width-1;
      if(ty>=(int)c->texture_height)ty=(int)c->texture_height-1;
      ti=((unsigned int)ty*c->texture_width+(unsigned int)tx)*3u;
      red=red*c->texture_pixels[ti]/255;green=green*c->texture_pixels[ti+1u]/255;blue=blue*c->texture_pixels[ti+2u]/255;
     }
     at=index*3u;c->color[at]=(unsigned char)kixgl_clamp(red,0,255);
     c->color[at+1u]=(unsigned char)kixgl_clamp(green,0,255);c->color[at+2u]=(unsigned char)kixgl_clamp(blue,0,255);
    }
   }
   w0+=step0x;w1+=step1x;w2+=step2x;
  }
  row0+=step0y;row1+=step1y;row2+=step2y;
 }
}
static inline int kixglInit(KixGLContext* c,const KixProgramAPI* api,const char* title){
 unsigned char* raw;unsigned int pixels;if(!c||!api||!api->alloc||!api->free||!api->gui_open||!api->gui_blit||!api->gui_poll_key)return 0;
 raw=(unsigned char*)c;for(unsigned int i=0;i<sizeof(*c);++i)raw[i]=0;c->api=api;c->width=KIXGL_MAX_WIDTH;c->height=KIXGL_MAX_HEIGHT;
 pixels=(unsigned int)c->width*(unsigned int)c->height;c->color=(unsigned char*)api->alloc(pixels*3u);c->depth=(int*)api->alloc(pixels*(unsigned int)sizeof(int));
 if(!c->color||!c->depth){if(c->color)api->free(c->color);if(c->depth)api->free(c->depth);c->color=0;c->depth=0;return 0;}
 c->window=api->gui_open(title);if(!c->window){api->free(c->depth);api->free(c->color);c->depth=0;c->color=0;return 0;}
 c->ready=1;c->depth_test=1;c->frames=0;c->camera_z=-210;c->zoom=180;c->rotation_x=18;
 c->light_enabled=1;c->light_x=55;c->light_y=90;c->light_z=120;c->light_intensity=220;c->light_radius=300;c->ambient=48;return 1;
}
static inline void kixglShutdown(KixGLContext* c){
 if(!c||!c->ready)return;(void)c->api->gui_close(c->window);c->api->free(c->depth);c->api->free(c->color);
 c->ready=0;c->depth=0;c->color=0;c->window=0;
}
static inline void kixglSetCamera(KixGLContext* c,int x,int y,int z,int yaw,int pitch){if(c){c->camera_x=x;c->camera_y=y;c->camera_z=z;c->camera_yaw=yaw;c->camera_pitch=kixgl_clamp(pitch,-85,85);}}
static inline void kixglSetZoom(KixGLContext* c,int zoom){if(c)c->zoom=kixgl_clamp(zoom,80,360);}
static inline void kixglSetDirectionalLight(KixGLContext* c,int x,int y,int z,int intensity){if(c){c->light_type=0;c->light_x=x;c->light_y=y;c->light_z=z;c->light_intensity=kixgl_clamp(intensity,0,255);}}
static inline void kixglSetPointLight(KixGLContext* c,int x,int y,int z,int intensity,int radius){if(c){c->light_type=1;c->light_x=x;c->light_y=y;c->light_z=z;c->light_intensity=kixgl_clamp(intensity,0,255);c->light_radius=kixgl_clamp(radius,1,1024);}}
static inline void kixglSetPerspectiveCorrection(KixGLContext* c,int enabled){if(c)c->texture_perspective=enabled?1:0;}
static inline void kixglSetBackfaceCulling(KixGLContext* c,int enabled){if(c)c->backface_culling=enabled?1:0;}
static inline void kixglSetAmbient(KixGLContext* c,int ambient){if(c)c->ambient=kixgl_clamp(ambient,0,255);}
static inline void kixglEnableLighting(KixGLContext* c,int enabled){if(c)c->light_enabled=enabled?1:0;}
static inline void kixgl_glEnable(KixGLContext* c,unsigned int cap){if(c&&cap==GL_DEPTH_TEST)c->depth_test=1;}
static inline void kixgl_glLoadIdentity(KixGLContext* c){if(c){c->rotation_x=0;c->rotation_y=0;c->rotation_z=0;}}
static inline void kixgl_glRotatef(KixGLContext* c,int d,int x,int y,int z){if(!c)return;if(x&&!y&&!z)c->rotation_x+=d;else if(y&&!x&&!z)c->rotation_y+=d;else if(z&&!x&&!y)c->rotation_z+=d;}
static inline void kixgl_glClearColor(KixGLContext* c,int r,int g,int b){if(c){c->clear_red=kixgl_clamp(r,0,255);c->clear_green=kixgl_clamp(g,0,255);c->clear_blue=kixgl_clamp(b,0,255);}}
static inline void kixgl_glClear(KixGLContext* c,unsigned int mask){
 unsigned int count;if(!c||!c->ready)return;count=(unsigned int)c->width*(unsigned int)c->height;
 if(mask&GL_COLOR_BUFFER_BIT)for(unsigned int i=0;i<count;++i){unsigned int at=i*3u;c->color[at]=(unsigned char)c->clear_red;c->color[at+1u]=(unsigned char)c->clear_green;c->color[at+2u]=(unsigned char)c->clear_blue;}
 if(mask&GL_DEPTH_BUFFER_BIT)for(unsigned int i=0;i<count;++i)c->depth[i]=0x7fffffff;
}
static inline void kixgl_glBegin(KixGLContext* c,unsigned int mode){if(c){c->mode=(int)mode;c->vertex_count=0;}}
static inline void kixgl_glColor3ub(KixGLContext* c,int r,int g,int b){if(c){c->red=kixgl_clamp(r,0,255);c->green=kixgl_clamp(g,0,255);c->blue=kixgl_clamp(b,0,255);}}
static inline void kixglTexCoord2i(KixGLContext* c,int u,int v){if(c){c->texture_u=kixgl_clamp(u,-65536,131071);c->texture_v=kixgl_clamp(v,-65536,131071);}}
/* Bind caller-owned RGB24 pixels (nearest sampling, at most 128x128). Keep the buffer alive while bound. */
static inline int kixglBindTextureRGB24(KixGLContext* c,const unsigned char* pixels,unsigned int width,unsigned int height,int repeat){
 if(!c||!pixels||!width||!height||width>128u||height>128u||width>16384u/height)return 0;
 c->texture_pixels=pixels;c->texture_width=width;c->texture_height=height;c->texture_repeat=repeat?1:0;c->texture_enabled=1;return 1;
}
static inline void kixglUnbindTexture(KixGLContext* c){if(c){c->texture_pixels=0;c->texture_width=0;c->texture_height=0;c->texture_enabled=0;}}
static inline void kixgl_glVertex3i(KixGLContext* c,int x,int y,int z){KixGLVertex* v;if(!c||(c->mode!=(int)GL_TRIANGLES&&c->mode!=(int)GL_POLYGON)||c->vertex_count>=16)return;v=&c->vertices[c->vertex_count++];v->x=x;v->y=y;v->z=z;v->r=c->red;v->g=c->green;v->b=c->blue;v->u=c->texture_u;v->v=c->texture_v;}
static inline void kixgl_submit_triangle(KixGLContext* c,const KixGLVertex* v0,const KixGLVertex* v1,const KixGLVertex* v2){
 KixGLVertex a=*v0,b=*v1,d=*v2;int shade;
 kixgl_update_transform_cache(c);
 kixgl_transform_model(c,a.x,a.y,a.z,&a.world_x,&a.world_y,&a.world_z);
 kixgl_transform_model(c,b.x,b.y,b.z,&b.world_x,&b.world_y,&b.world_z);
 kixgl_transform_model(c,d.x,d.y,d.z,&d.world_x,&d.world_y,&d.world_z);
 shade=kixgl_light_factor(c,&a,&b,&d);
 a.r=a.r*shade/255;a.g=a.g*shade/255;a.b=a.b*shade/255;
 b.r=b.r*shade/255;b.g=b.g*shade/255;b.b=b.b*shade/255;
 d.r=d.r*shade/255;d.g=d.g*shade/255;d.b=d.b*shade/255;
 kixgl_project_world(c,a.world_x,a.world_y,a.world_z,&a.x,&a.y,&a.z);
 kixgl_project_world(c,b.world_x,b.world_y,b.world_z,&b.x,&b.y,&b.z);
 kixgl_project_world(c,d.world_x,d.world_y,d.world_z,&d.x,&d.y,&d.z);
 {
  KixGLVertex* v[3]={&a,&b,&d};
  for(int i=0;i<3;++i){
   int iz=v[i]->z>0?256/v[i]->z:1;if(iz<1)iz=1;
   v[i]->inv_z=iz;v[i]->u_over_z=(v[i]->u*iz)/256;v[i]->v_over_z=(v[i]->v*iz)/256;
  }
 }
 kixgl_raster_triangle(c,&a,&b,&d);
}
static inline void kixgl_glEnd(KixGLContext* c){
 if(!c||!c->ready){if(c)c->vertex_count=0;return;}
 if(c->mode==(int)GL_TRIANGLES&&c->vertex_count==3)
  kixgl_submit_triangle(c,&c->vertices[0],&c->vertices[1],&c->vertices[2]);
 else if(c->mode==(int)GL_POLYGON&&c->vertex_count>=3)
  for(int i=1;i+1<c->vertex_count;++i)
   kixgl_submit_triangle(c,&c->vertices[0],&c->vertices[i],&c->vertices[i+1]);
 c->vertex_count=0;
}
static inline int kixgl_glFlush(KixGLContext* c){if(!c||!c->ready)return 0;if(c->api->gui_blit(c->window,c->color,(unsigned int)c->width,(unsigned int)c->height)!=0)return 0;++c->frames;if(c->api->sleep)c->api->sleep(3u);return 1;}
#define glEnable(c,a) kixgl_glEnable((c),(a))
#define glLoadIdentity(c) kixgl_glLoadIdentity((c))
#define glRotatef(c,d,x,y,z) kixgl_glRotatef((c),(d),(x),(y),(z))
#define glClearColor(c,r,g,b) kixgl_glClearColor((c),(int)((r)*255),(int)((g)*255),(int)((b)*255))
#define glClear(c,m) kixgl_glClear((c),(m))
#define glBegin(c,m) kixgl_glBegin((c),(m))
#define glColor3ub(c,r,g,b) kixgl_glColor3ub((c),(r),(g),(b))
#define glVertex3f(c,x,y,z) kixgl_glVertex3i((c),(int)((x)*100),(int)((y)*100),(int)((z)*100))
#define glEnd(c) kixgl_glEnd((c))
#define glFlush(c) kixgl_glFlush((c))
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#endif
