#ifndef KIXGL_WORLD_H
#define KIXGL_WORLD_H
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#endif
/* Integer-only 3D queries for freestanding KIX OS applications.
   Ray directions use Q10 units: 1024 represents one world unit per distance unit. */
typedef struct KixGLVec3i { int x,y,z; } KixGLVec3i;
typedef struct KixGLAABB { KixGLVec3i min,max; } KixGLAABB;
typedef struct KixGLRay { KixGLVec3i origin,direction; } KixGLRay;
typedef struct KixGLRayHit {
 int hit,distance,normal_x,normal_y,normal_z;
 unsigned int collider_index;
} KixGLRayHit;
static inline int kixgl_world_coord_valid(int v){return v>=-1000000&&v<=1000000;}
static inline int kixgl_aabb_valid(const KixGLAABB* b){
 return b&&kixgl_world_coord_valid(b->min.x)&&kixgl_world_coord_valid(b->min.y)&&
  kixgl_world_coord_valid(b->min.z)&&kixgl_world_coord_valid(b->max.x)&&
  kixgl_world_coord_valid(b->max.y)&&kixgl_world_coord_valid(b->max.z)&&
  b->min.x<=b->max.x&&b->min.y<=b->max.y&&b->min.z<=b->max.z;
}
static inline int kixgl_aabb_overlaps(const KixGLAABB* a,const KixGLAABB* b){
 return kixgl_aabb_valid(a)&&kixgl_aabb_valid(b)&&
  a->min.x<b->max.x&&a->max.x>b->min.x&&
  a->min.y<b->max.y&&a->max.y>b->min.y&&
  a->min.z<b->max.z&&a->max.z>b->min.z;
}
static inline int kixgl_aabb_translate(KixGLAABB* b,int dx,int dy,int dz){
 int minx,maxx,miny,maxy,minz,maxz;
 if(!kixgl_aabb_valid(b)||dx < -2000000||dx>2000000||
    dy < -2000000||dy>2000000||dz < -2000000||dz>2000000)return 0;
 minx=b->min.x+dx;maxx=b->max.x+dx;
 miny=b->min.y+dy;maxy=b->max.y+dy;
 minz=b->min.z+dz;maxz=b->max.z+dz;
 if(!kixgl_world_coord_valid(minx)||!kixgl_world_coord_valid(maxx)||
    !kixgl_world_coord_valid(miny)||!kixgl_world_coord_valid(maxy)||
    !kixgl_world_coord_valid(minz)||!kixgl_world_coord_valid(maxz))return 0;
 b->min.x=minx;b->max.x=maxx;b->min.y=miny;b->max.y=maxy;b->min.z=minz;b->max.z=maxz;
 return 1;
}
/* Moves a box out along its smallest penetration axis. Returns 1 when a collision was resolved. */
static inline int kixgl_aabb_resolve(KixGLAABB* moving,const KixGLAABB* solid,KixGLVec3i* correction){
 int ox,oy,oz,ac,bc;
 if(correction){correction->x=0;correction->y=0;correction->z=0;}
 if(!kixgl_aabb_overlaps(moving,solid))return 0;
 ox=(moving->max.x<solid->max.x?moving->max.x:solid->max.x)-(moving->min.x>solid->min.x?moving->min.x:solid->min.x);
 oy=(moving->max.y<solid->max.y?moving->max.y:solid->max.y)-(moving->min.y>solid->min.y?moving->min.y:solid->min.y);
 oz=(moving->max.z<solid->max.z?moving->max.z:solid->max.z)-(moving->min.z>solid->min.z?moving->min.z:solid->min.z);
 if(ox<=oy&&ox<=oz){ac=moving->min.x+moving->max.x;bc=solid->min.x+solid->max.x;int d=ac<bc?-ox:ox;if(!kixgl_aabb_translate(moving,d,0,0))return 0;if(correction)correction->x=d;}
 else if(oy<=oz){ac=moving->min.y+moving->max.y;bc=solid->min.y+solid->max.y;int d=ac<bc?-oy:oy;if(!kixgl_aabb_translate(moving,0,d,0))return 0;if(correction)correction->y=d;}
 else{ac=moving->min.z+moving->max.z;bc=solid->min.z+solid->max.z;int d=ac<bc?-oz:oz;if(!kixgl_aabb_translate(moving,0,0,d))return 0;if(correction)correction->z=d;}
 return 1;
}
static inline int kixgl_ray_aabb(const KixGLRay* ray,const KixGLAABB* box,KixGLRayHit* hit){
 int o[3],d[3],lo[3],hi[3],axis,normal_axis=-1,normal_sign=0;
 int near_t=0,far_t=0x7FFFFFFF;
 if(hit){hit->hit=0;hit->distance=0;hit->normal_x=hit->normal_y=hit->normal_z=0;hit->collider_index=0;}
 if(!ray||!kixgl_aabb_valid(box)||!kixgl_world_coord_valid(ray->origin.x)||
    !kixgl_world_coord_valid(ray->origin.y)||!kixgl_world_coord_valid(ray->origin.z)||
    !kixgl_world_coord_valid(ray->direction.x)||!kixgl_world_coord_valid(ray->direction.y)||
    !kixgl_world_coord_valid(ray->direction.z)||
    (!ray->direction.x&&!ray->direction.y&&!ray->direction.z))return 0;
 o[0]=ray->origin.x;o[1]=ray->origin.y;o[2]=ray->origin.z;
 d[0]=ray->direction.x;d[1]=ray->direction.y;d[2]=ray->direction.z;
 lo[0]=box->min.x;lo[1]=box->min.y;lo[2]=box->min.z;
 hi[0]=box->max.x;hi[1]=box->max.y;hi[2]=box->max.z;
 for(axis=0;axis<3;++axis){
  int t1,t2;int sign;
  if(!d[axis]){if(o[axis]<lo[axis]||o[axis]>hi[axis])return 0;continue;}
  /* Coordinates are bounded to +/-1,000,000, so Q10 numerators fit int32. */
  t1=((lo[axis]-o[axis])*1024)/d[axis];
  t2=((hi[axis]-o[axis])*1024)/d[axis];sign=d[axis]>0?-1:1;
  if(t1>t2){int t=t1;t1=t2;t2=t;sign=-sign;}
  if(t1>near_t){near_t=t1;normal_axis=axis;normal_sign=sign;}
  if(t2<far_t)far_t=t2;
  if(near_t>far_t)return 0;
 }
 if(far_t<0)return 0;
 if(hit){
  hit->hit=1;hit->distance=(int)(near_t>0?near_t:0);
  if(normal_axis==0)hit->normal_x=normal_sign;
  else if(normal_axis==1)hit->normal_y=normal_sign;
  else if(normal_axis==2)hit->normal_z=normal_sign;
 }
 return 1;
}
static inline int kixgl_raycast_aabbs(const KixGLRay* ray,const KixGLAABB* boxes,unsigned int count,KixGLRayHit* result){
 unsigned int i;int found=0;KixGLRayHit best;
 best.hit=0;best.distance=0x7FFFFFFF;best.normal_x=best.normal_y=best.normal_z=0;best.collider_index=0;
 if(!ray||(!boxes&&count)||count>1024u)return 0;
 for(i=0;i<count;++i){KixGLRayHit candidate;if(kixgl_ray_aabb(ray,&boxes[i],&candidate)&&(!found||candidate.distance<best.distance)){candidate.collider_index=i;best=candidate;found=1;}}
 if(result){if(found)*result=best;else{result->hit=0;result->distance=0;result->normal_x=result->normal_y=result->normal_z=0;result->collider_index=0;}}
 return found;
}
#endif
