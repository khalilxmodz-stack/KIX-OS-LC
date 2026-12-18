#include "unicode.hpp"
#include "filesystem.hpp"
#include "memory.hpp"

namespace {
const u32 FONT_HEADER_SIZE=32u;
const u32 FONT_MAX_FILE=4u*1024u*1024u;
const u32 FONT_MAX_GLYPHS=65536u;
u8* font_data=0;
bool font_load_attempted=false;
u32 font_size=0,font_glyph_count=0,font_map_offset=0,font_glyph_offset=0;
u32 font_width=0,font_height=0,font_bytes_per_glyph=0;
u32 read_le32(const u8* p){return (u32)p[0]|((u32)p[1]<<8)|((u32)p[2]<<16)|((u32)p[3]<<24);}
bool range_inside(u32 offset,u32 length,u32 total){return offset<=total&&length<=total-offset;}
}
bool unicode_font_load(const char* path){
 font_load_attempted=true;
 u32 size=0;
 if(!path||!filesystem_ready()||!filesystem_file_size(path,&size)||
    size<FONT_HEADER_SIZE||size>FONT_MAX_FILE)return false;
 u8* candidate=(u8*)kmalloc(size+1u);
 if(!candidate)return false;
 u32 actual=0;
 if(!filesystem_read_file(path,(char*)candidate,size+1u,&actual)||actual!=size){
  kfree(candidate);return false;
 }
 if(candidate[0]!='K'||candidate[1]!='X'||candidate[2]!='U'||candidate[3]!='F'||
    read_le32(candidate+4u)!=1u){
  kfree(candidate);return false;
 }
 const u32 count=read_le32(candidate+8u),width=read_le32(candidate+12u);
 const u32 height=read_le32(candidate+16u),map_offset=read_le32(candidate+20u);
 const u32 glyph_offset=read_le32(candidate+24u),glyph_bytes=read_le32(candidate+28u);
 if(!count||count>FONT_MAX_GLYPHS||width!=16u||height!=16u||glyph_bytes!=32u||
    map_offset<FONT_HEADER_SIZE||count>0xFFFFFFFFu/8u||
    !range_inside(map_offset,count*8u,size)||glyph_offset<map_offset+count*8u||
    !range_inside(glyph_offset,count*glyph_bytes,size)){
  kfree(candidate);return false;
 }
 u32 previous=0;
 for(u32 i=0;i<count;++i){
  const u8* entry=candidate+map_offset+i*8u;
  const u32 codepoint=read_le32(entry),glyph=read_le32(entry+4u)&0x7FFFFFFFu;
  if(codepoint>0xFFFFu||(codepoint>=0xD800u&&codepoint<=0xDFFFu)||
     glyph>=count||(i&&codepoint<=previous)){
   kfree(candidate);return false;
  }
  previous=codepoint;
 }
 u8* old=font_data;
 font_data=candidate;font_size=size;font_glyph_count=count;
 font_map_offset=map_offset;font_glyph_offset=glyph_offset;
 font_width=width;font_height=height;font_bytes_per_glyph=glyph_bytes;
 if(old)kfree(old);
 return true;
}
bool unicode_font_ensure_loaded(){
 if(font_data)return true;
 if(font_load_attempted)return false;
 font_load_attempted=true;
 return unicode_font_load("KIXUNI.KXF");
}
bool unicode_font_active(){return font_data!=0;}
u32 unicode_font_glyph_count(){return font_data?font_glyph_count:0u;}
bool unicode_font_get_glyph(u32 codepoint,const u8** bitmap,u32* width,u32* height,u32* row_bytes){
 if(!font_data||!bitmap||!width||!height||!row_bytes||codepoint>0xFFFFu)return false;
 u32 lo=0,hi=font_glyph_count;
 while(lo<hi){
  const u32 mid=lo+(hi-lo)/2u;
  const u32 value=read_le32(font_data+font_map_offset+mid*8u);
  if(value<codepoint)lo=mid+1u;else hi=mid;
 }
 if(lo>=font_glyph_count||read_le32(font_data+font_map_offset+lo*8u)!=codepoint)return false;
 const u32 encoded=read_le32(font_data+font_map_offset+lo*8u+4u);
 const u32 glyph=encoded&0x7FFFFFFFu;
 const u32 glyph_width=(encoded&0x80000000u)?8u:16u;
 const u32 offset=font_glyph_offset+glyph*font_bytes_per_glyph;
 if(!range_inside(offset,font_bytes_per_glyph,font_size))return false;
 *bitmap=font_data+offset;*width=glyph_width;*height=font_height;*row_bytes=(glyph_width+7u)/8u;
 return true;
}
bool unicode_font_self_test(){
 if(!font_data)return false;
 const u32 probes[4]={0x0041u,0x0627u,0x20ACu,0x4E2Du};
 for(u32 i=0;i<4u;++i){
  const u8* bitmap=0;u32 width=0,height=0,stride=0;
  if(!unicode_font_get_glyph(probes[i],&bitmap,&width,&height,&stride)||
     !bitmap||(width!=8u&&width!=16u)||height!=16u||stride!=(width/8u))return false;
 }
 return true;
}
