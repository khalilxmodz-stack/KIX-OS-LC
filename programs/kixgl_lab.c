#include "kixgl.h"
#include "kixgl_world.h"
#include "raylib.h"
#include "kix_ui.h"
#define W 320u
#define H 240u
static KixRaylibWindow window3d;
static const unsigned char checker[8u*8u*3u]={
 18,42,68, 18,42,68, 34,176,226, 34,176,226, 18,42,68, 18,42,68, 34,176,226, 34,176,226,
 18,42,68, 18,42,68, 34,176,226, 34,176,226, 18,42,68, 18,42,68, 34,176,226, 34,176,226,
 34,176,226, 34,176,226, 18,42,68, 18,42,68, 34,176,226, 34,176,226, 18,42,68, 18,42,68,
 34,176,226, 34,176,226, 18,42,68, 18,42,68, 34,176,226, 34,176,226, 18,42,68, 18,42,68,
 18,42,68, 18,42,68, 34,176,226, 34,176,226, 18,42,68, 18,42,68, 34,176,226, 34,176,226,
 18,42,68, 18,42,68, 34,176,226, 34,176,226, 18,42,68, 18,42,68, 34,176,226, 34,176,226,
 34,176,226, 34,176,226, 18,42,68, 18,42,68, 34,176,226, 34,176,226, 18,42,68, 18,42,68,
 34,176,226, 34,176,226, 18,42,68, 18,42,68, 34,176,226, 34,176,226, 18,42,68, 18,42,68
};
static void draw_textured_triangle(int x0,int y0,int z0,int u0,int v0,int x1,int y1,int z1,int u1,int v1,int x2,int y2,int z2,int u2,int v2){
 KixGLContext* g=&window3d.gl;kixgl_glBegin(g,GL_TRIANGLES);kixgl_glColor3ub(g,255,255,255);
 kixglTexCoord2i(g,u0,v0);kixgl_glVertex3i(g,x0,y0,z0);
 kixglTexCoord2i(g,u1,v1);kixgl_glVertex3i(g,x1,y1,z1);
 kixglTexCoord2i(g,u2,v2);kixgl_glVertex3i(g,x2,y2,z2);kixgl_glEnd(g);
}
static void draw_cube(void){
 const int s=58;
 draw_textured_triangle(-s,-s,s,0,65535,s,-s,s,65535,65535,s,s,s,65535,0);
 draw_textured_triangle(-s,-s,s,0,65535,s,s,s,65535,0,-s,s,s,0,0);
 draw_textured_triangle(s,-s,-s,0,65535,-s,-s,-s,65535,65535,-s,s,-s,65535,0);
 draw_textured_triangle(s,-s,-s,0,65535,-s,s,-s,65535,0,s,s,-s,0,0);
 draw_textured_triangle(-s,-s,-s,0,65535,-s,-s,s,65535,65535,-s,s,s,65535,0);
 draw_textured_triangle(-s,-s,-s,0,65535,-s,s,s,65535,0,-s,s,-s,0,0);
 draw_textured_triangle(s,-s,s,0,65535,s,-s,-s,65535,65535,s,s,-s,65535,0);
 draw_textured_triangle(s,-s,s,0,65535,s,s,-s,65535,0,s,s,s,0,0);
 draw_textured_triangle(-s,s,s,0,65535,s,s,s,65535,65535,s,s,-s,65535,0);
 draw_textured_triangle(-s,s,s,0,65535,s,s,-s,65535,0,-s,s,-s,0,0);
 draw_textured_triangle(-s,-s,-s,0,65535,s,-s,-s,65535,65535,s,-s,s,65535,0);
 draw_textured_triangle(-s,-s,-s,0,65535,s,-s,s,65535,0,-s,-s,s,0,0);
}
static int world_tests(void){
 KixGLRay ray={{0,0,0},{0,0,1024}};KixGLAABB box={{-10,-10,50},{10,10,70}};
 KixGLRayHit hit;KixGLAABB player={{0,0,0},{12,20,12}},wall={{10,-5,-5},{30,25,18}};KixGLVec3i correction;
 if(!kixgl_ray_aabb(&ray,&box,&hit)||hit.distance!=50||hit.normal_z!=-1)return 0;
 if(!kixgl_aabb_overlaps(&player,&wall)||!kixgl_aabb_resolve(&player,&wall,&correction))return 0;
 if(kixgl_aabb_overlaps(&player,&wall))return 0;
 return 1;
}
void _start(const KixProgramAPI* api){
 if(!api||!InitWindow(&window3d,api,"KIXGL Textures and World Lab",W,H))return;
 if(!kixglBindTextureRGB24(&window3d.gl,checker,8u,8u,1)){CloseWindow(&window3d);return;}
 api->puts("KIXGL_TEXTURE_MAPPING_PASS\n");
 if(world_tests())api->puts("KIXGL_RAYCAST_COLLISION_PASS\n");else api->puts("KIXGL_RAYCAST_COLLISION_FAIL\n");
 kixgl_glClearColor(&window3d.gl,7,16,29);kixgl_glClear(&window3d.gl,GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
 kixglSetCamera(&window3d.gl,0,0,-245,0,0);kixglSetDirectionalLight(&window3d.gl,70,90,120,220);kixglSetAmbient(&window3d.gl,72);
 window3d.gl.rotation_x=24;window3d.gl.rotation_y=32;draw_cube();
 kixui_text(window3d.gl.color,W,H,8,7,"KIXGL TEXTURE MAPPING",160,225,255);
 kixui_text(window3d.gl.color,W,H,8,220,"RAY/AABB TESTS  |  ESC CLOSE",145,205,225);
 if(EndDrawing(&window3d))api->puts("KIXGL_TEXTURE_FRAME_PASS\n");
 while(!WindowShouldClose(&window3d)){int key=PollInput(&window3d);if(key==KIX_KEY_LEFT)window3d.gl.rotation_y-=5;else if(key==KIX_KEY_RIGHT)window3d.gl.rotation_y+=5;else if(key==KIX_KEY_UP)window3d.gl.rotation_x-=5;else if(key==KIX_KEY_DOWN)window3d.gl.rotation_x+=5;if(key>=0&&key!=27){kixgl_glClear(&window3d.gl,GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);draw_cube();kixui_text(window3d.gl.color,W,H,8,7,"KIXGL TEXTURE MAPPING",160,225,255);kixui_text(window3d.gl.color,W,H,8,220,"ARROWS ROTATE  |  ESC CLOSE",145,205,225);(void)EndDrawing(&window3d);}api->sleep(1u);}
 CloseWindow(&window3d);api->puts("KIXGL_LAB_DONE\n");
}
