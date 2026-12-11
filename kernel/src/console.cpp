#include "console.hpp"
#include "filesystem.hpp"
#include "service.hpp"
#include "font8x8.hpp"
#include "paging.hpp"
#include "memory.hpp"
#include "window.hpp"
#include "unicode.hpp"

void window_render_all();
void window_render_region(u32 x, u32 y, u32 width, u32 height);
bool window_mouse_update(u32 mouse_x, u32 mouse_y, i32 dx, i32 dy, u8 buttons);
bool window_region_covered(u32 x, u32 y, u32 width, u32 height);

void console_write_number(u32 value);
void console_write_hex(u32 value);

namespace {
void draw_codepoint(u32 x,u32 y,u32 codepoint,u32 color);
const u32 VGA_WIDTH=80u,VGA_HEIGHT=25u;
const u32 MAX_COLUMNS=160u,MAX_ROWS=80u;
volatile u16* const VGA_MEMORY=(volatile u16*)0xB8000;
struct Cell { u32 character; u8 color; };
Cell cells[MAX_COLUMNS*MAX_ROWS];
u32 cursor_x=0,cursor_y=0,terminal_columns=VGA_WIDTH,terminal_rows=VGA_HEIGHT;
u8 terminal_color=0x0Bu;
bool framebuffer_active=false;
volatile u8* framebuffer=0;
volatile u8* framebuffer_device=0;
u8* framebuffer_backbuffer=0;
u32 framebuffer_width=0,framebuffer_height=0,framebuffer_pitch=0;
u8 framebuffer_bpp=32u;
u8 red_position=16u,red_size=8u,green_position=8u,green_size=8u,blue_position=0u,blue_size=8u;
u32 panel_x=0,panel_y=0,panel_width=0,panel_height=0,body_x=0,body_y=0,body_width=0,body_height=0;
u32 mouse_x=0,mouse_y=0,drag_offset_x=0,drag_offset_y=0;
u8 previous_mouse_buttons=0;
bool terminal_dragging=false;
bool terminal_visible=true;
const u32 TASKBAR_HEIGHT=34u;
bool gui_clip_active=false;
u32 gui_clip_left=0,gui_clip_top=0,gui_clip_right=0,gui_clip_bottom=0;
u32 background_theme=0u;
const u32 WALLPAPER_MAX_WIDTH=512u,WALLPAPER_MAX_HEIGHT=512u;
u8 wallpaper_pixels[WALLPAPER_MAX_WIDTH*WALLPAPER_MAX_HEIGHT*3u];
u32 wallpaper_width=0u,wallpaper_height=0u;
bool wallpaper_image_active=false;
u32 utf8_stream_codepoint=0u,utf8_stream_minimum=0u;
u32 utf8_stream_remaining=0u;

inline void outb(u16 port,u8 value){asm volatile("outb %0,%1"::"a"(value),"Nd"(port));}
inline u8 inb(u16 port){u8 value;asm volatile("inb %1,%0":"=a"(value):"Nd"(port));return value;}
u8 rtc_read_register(u8 reg){outb(0x70u,reg);return inb(0x71u);}
u8 rtc_bcd_to_binary(u8 value){return (u8)((value&0x0Fu)+((value>>4)*10u));}
bool rtc_read_clock(u8* hour,u8* minute,u8* second){
 if(!hour||!minute||!second)return false;
 for(u32 attempt=0;attempt<4u;++attempt){
  if(rtc_read_register(0x0Au)&0x80u)continue;
  u8 sec=rtc_read_register(0x00u),min=rtc_read_register(0x02u),hr=rtc_read_register(0x04u);
  u8 mode=rtc_read_register(0x0Bu),again=rtc_read_register(0x00u);
  if(sec!=again)continue;
  const bool binary=(mode&0x04u)!=0,twenty_four=(mode&0x02u)!=0;
  const bool pm=(hr&0x80u)!=0;hr=(u8)(hr&0x7Fu);
  if(!binary){sec=rtc_bcd_to_binary(sec);min=rtc_bcd_to_binary(min);hr=rtc_bcd_to_binary(hr);}
  if(!twenty_four){hr=(u8)(hr%12u);if(pm)hr=(u8)(hr+12u);}
  if(hr>23u||min>59u||sec>59u)return false;
  *hour=hr;*minute=min;*second=sec;return true;
 }
 return false;
}
void make_clock_text(char* output){
 u8 h=0,m=0,s=0;
 if(!rtc_read_clock(&h,&m,&s)){output[0]='-';output[1]='-';output[2]=':';output[3]='-';output[4]='-';output[5]=':';output[6]='-';output[7]='-';output[8]=0;return;}
 output[0]=(char)('0'+h/10u);output[1]=(char)('0'+h%10u);output[2]=':';
 output[3]=(char)('0'+m/10u);output[4]=(char)('0'+m%10u);output[5]=':';
 output[6]=(char)('0'+s/10u);output[7]=(char)('0'+s%10u);output[8]=0;
}
void flush_rect(u32 x,u32 y,u32 width,u32 height){
 if(!framebuffer_backbuffer||!framebuffer_device||!width||!height||
    x>=framebuffer_width||y>=framebuffer_height)return;
 if(width>framebuffer_width-x)width=framebuffer_width-x;
 if(height>framebuffer_height-y)height=framebuffer_height-y;
 const u32 bytes_per_pixel=framebuffer_bpp/8u;
 const u32 row_bytes=width*bytes_per_pixel;
 for(u32 row=0;row<height;++row){
  const u32 offset=(y+row)*framebuffer_pitch+x*bytes_per_pixel;
  const u8* source=(const u8*)framebuffer+offset;
  volatile u8* destination=framebuffer_device+offset;
  if(bytes_per_pixel==4u&&!(offset&3u)&&!(framebuffer_pitch&3u)){
   const u32* src32=(const u32*)source;
   volatile u32* dst32=(volatile u32*)destination;
   for(u32 pixel=0;pixel<width;++pixel)dst32[pixel]=src32[pixel];
  }else{
   for(u32 byte=0;byte<row_bytes;++byte)destination[byte]=source[byte];
  }
 }
}
void flush_full(){flush_rect(0u,0u,framebuffer_width,framebuffer_height);}
void flush_if_unclipped(u32 x,u32 y,u32 width,u32 height){
 if(!gui_clip_active)flush_rect(x,y,width,height);
}

u16 make_cell(u8 value,u8 color){return(u16)value|((u16)color<<8);}
void update_hardware_cursor(){
 if(framebuffer_active)return;
 const u16 position=(u16)(cursor_y*VGA_WIDTH+cursor_x);
 outb(0x3D4u,0x0Fu);outb(0x3D5u,(u8)position);
 outb(0x3D4u,0x0Eu);outb(0x3D5u,(u8)(position>>8));
}
u32 read_le32(const u8* p){return(u32)p[0]|((u32)p[1]<<8)|((u32)p[2]<<16)|((u32)p[3]<<24);}
u32 channel_to_mask(u8 value,u8 bits){if(!bits)return 0u;if(bits>=8u)return value;return(u32)value>>(8u-bits);}
u32 pack_channel(u8 value,u8 bits,u8 shift){if(!bits||bits>8u||shift>=32u)return 0u;return channel_to_mask(value,bits)<<shift;}
u8 unpack_channel(u32 pixel,u8 bits,u8 shift){
 if(!bits||bits>8u||shift>=32u)return 0u;
 const u32 value=(pixel>>shift)&((1u<<bits)-1u);
 return bits>=8u?(u8)value:(u8)(value<<(8u-bits));
}
u32 pack_rgb(u8 r,u8 g,u8 b){
 return pack_channel(r,red_size,red_position)|pack_channel(g,green_size,green_position)|pack_channel(b,blue_size,blue_position);
}
void put_pixel(u32 x,u32 y,u32 color){
 if(!framebuffer_active||x>=framebuffer_width||y>=framebuffer_height)return;
 if(gui_clip_active&&(x<gui_clip_left||x>=gui_clip_right||y<gui_clip_top||y>=gui_clip_bottom))return;
 volatile u8* pixel=framebuffer+y*framebuffer_pitch+x*(framebuffer_bpp/8u);
 if(framebuffer_bpp==16u)*((volatile u16*)pixel)=(u16)color;
 else if(framebuffer_bpp==24u){pixel[0]=(u8)color;pixel[1]=(u8)(color>>8);pixel[2]=(u8)(color>>16);}
 else *((volatile u32*)pixel)=color;
}
u32 read_pixel(u32 x,u32 y){
 if(!framebuffer_active||x>=framebuffer_width||y>=framebuffer_height)return 0;
 volatile u8* pixel=framebuffer+y*framebuffer_pitch+x*(framebuffer_bpp/8u);
 if(framebuffer_bpp==16u)return *((volatile u16*)pixel);
 if(framebuffer_bpp==24u)return (u32)pixel[0]|((u32)pixel[1]<<8)|((u32)pixel[2]<<16);
 return *((volatile u32*)pixel);
}
u32 mouse_underlay[117];
bool mouse_pointer_drawn=false;
void mouse_pointer_restore(){
 if(!framebuffer_active||!mouse_pointer_drawn)return;
 for(u32 row=0;row<13u;++row)for(u32 col=0;col<9u;++col)
  put_pixel(mouse_x+col,mouse_y+row,mouse_underlay[row*9u+col]);
 mouse_pointer_drawn=false;if(!gui_clip_active)flush_rect(mouse_x,mouse_y,9u,13u);
}
void mouse_pointer_draw(){
 if(!framebuffer_active||mouse_pointer_drawn)return;
 static const u16 shape[13]={0x001u,0x003u,0x007u,0x00Fu,0x01Fu,0x03Fu,0x07Fu,0x03Fu,0x01Fu,0x00Fu,0x01Bu,0x031u,0x060u};
 for(u32 row=0;row<13u;++row)for(u32 col=0;col<9u;++col){
  const u32 x=mouse_x+col,y=mouse_y+row;const bool active=(shape[row]&(1u<<col))!=0;
  mouse_underlay[row*9u+col]=read_pixel(x,y);
  if(x<framebuffer_width&&y<framebuffer_height&&active){
   const bool inner=col>0u&&col<8u&&row>0u&&row<12u&&
    (shape[row]&(1u<<(col-1u)))&&(shape[row]&(1u<<(col+1u)))&&
    (shape[row-1u]&(1u<<col))&&(shape[row+1u]&(1u<<col));
   put_pixel(x,y,pack_rgb(inner?235u:5u,inner?248u:17u,inner?255u:29u));
  }
 }
 mouse_pointer_drawn=true;if(!gui_clip_active)flush_rect(mouse_x,mouse_y,9u,13u);
}
void blend_pixel(u32 x,u32 y,u8 r,u8 g,u8 b,u8 alpha){
 if(!framebuffer_active||x>=framebuffer_width||y>=framebuffer_height)return;
 if(gui_clip_active&&(x<gui_clip_left||x>=gui_clip_right||y<gui_clip_top||y>=gui_clip_bottom))return;
 volatile u8* pixel=framebuffer+y*framebuffer_pitch+x*(framebuffer_bpp/8u);
 const u32 old=framebuffer_bpp==16u?*((volatile u16*)pixel):
  framebuffer_bpp==24u?((u32)pixel[0]|((u32)pixel[1]<<8)|((u32)pixel[2]<<16)):*((volatile u32*)pixel);
 const u32 inv=255u-alpha;
 const u8 nr=(u8)(((u32)r*alpha+(u32)unpack_channel(old,red_size,red_position)*inv)/255u);
 const u8 ng=(u8)(((u32)g*alpha+(u32)unpack_channel(old,green_size,green_position)*inv)/255u);
 const u8 nb=(u8)(((u32)b*alpha+(u32)unpack_channel(old,blue_size,blue_position)*inv)/255u);
 const u32 packed=pack_rgb(nr,ng,nb);
 if(framebuffer_bpp==16u)*((volatile u16*)pixel)=(u16)packed;
 else if(framebuffer_bpp==24u){pixel[0]=(u8)packed;pixel[1]=(u8)(packed>>8);pixel[2]=(u8)(packed>>16);}
 else *((volatile u32*)pixel)=packed;
}
void fill_rect(u32 x,u32 y,u32 width,u32 height,u32 color){
 if(!framebuffer_active)return;
 if(x>=framebuffer_width||y>=framebuffer_height)return;
 if(width>framebuffer_width-x)width=framebuffer_width-x;
 if(height>framebuffer_height-y)height=framebuffer_height-y;
 if(gui_clip_active){
  u32 right=x+width,bottom=y+height;
  if(x<gui_clip_left)x=gui_clip_left;
  if(y<gui_clip_top)y=gui_clip_top;
  if(right>gui_clip_right)right=gui_clip_right;
  if(bottom>gui_clip_bottom)bottom=gui_clip_bottom;
  if(right<=x||bottom<=y)return;
  width=right-x;height=bottom-y;
 }
 if(framebuffer_bpp==32u){
  for(u32 row=0;row<height;++row){volatile u32* out=(volatile u32*)(framebuffer+(y+row)*framebuffer_pitch+x*4u);for(u32 col=0;col<width;++col)out[col]=color;}
 }else if(framebuffer_bpp==16u){
  for(u32 row=0;row<height;++row){volatile u16* out=(volatile u16*)(framebuffer+(y+row)*framebuffer_pitch+x*2u);for(u32 col=0;col<width;++col)out[col]=(u16)color;}
 }else{
  for(u32 row=0;row<height;++row)for(u32 col=0;col<width;++col)put_pixel(x+col,y+row,color);
 }
}
void blend_rect(u32 x,u32 y,u32 width,u32 height,u8 r,u8 g,u8 b,u8 alpha){
 if(!framebuffer_active)return;
 if(x>=framebuffer_width||y>=framebuffer_height)return;
 if(width>framebuffer_width-x)width=framebuffer_width-x;
 if(height>framebuffer_height-y)height=framebuffer_height-y;
 if(gui_clip_active){
  u32 right=x+width,bottom=y+height;
  if(x<gui_clip_left)x=gui_clip_left;
  if(y<gui_clip_top)y=gui_clip_top;
  if(right>gui_clip_right)right=gui_clip_right;
  if(bottom>gui_clip_bottom)bottom=gui_clip_bottom;
  if(right<=x||bottom<=y)return;
  width=right-x;height=bottom-y;
 }
 for(u32 row=0;row<height;++row)for(u32 col=0;col<width;++col)blend_pixel(x+col,y+row,r,g,b,alpha);
}
void draw_char(u32 x,u32 y,char character,u32 color){
 if(!framebuffer_active||x+8u>framebuffer_width||y+12u>framebuffer_height)return;
 const u8 ch=(u8)character<128u?(u8)character:(u8)'?';
 const u8 red=unpack_channel(color,red_size,red_position);
 const u8 green=unpack_channel(color,green_size,green_position);
 const u8 blue=unpack_channel(color,blue_size,blue_position);
 /* KIX Smooth: coverage-filter the built-in 8x8 glyph in both axes. */
 for(u32 row=0;row<12u;++row){
  const u32 sample=(row*7u*256u)/11u,source_row=sample>>8,weight=sample&255u;
  const u32 next_row=source_row<7u?source_row+1u:source_row;
  const u8 top=kix_font8x8[ch][source_row],bottom=kix_font8x8[ch][next_row];
  for(u32 col=0;col<8u;++col){
   const u32 bit=1u<<col,left_bit=1u<<(col?col-1u:col),right_bit=1u<<(col<7u?col+1u:col);
   const u32 center_a=(top&bit)?255u:0u,center_b=(bottom&bit)?255u:0u;
   const u32 left_a=(top&left_bit)?255u:0u,left_b=(bottom&left_bit)?255u:0u;
   const u32 right_a=(top&right_bit)?255u:0u,right_b=(bottom&right_bit)?255u:0u;
   const u32 center=(center_a*(256u-weight)+center_b*weight)/256u;
   const u32 left=(left_a*(256u-weight)+left_b*weight)/256u;
   const u32 right=(right_a*(256u-weight)+right_b*weight)/256u;
   const u8 coverage=(u8)((left+2u*center+right)/4u);
   if(coverage)blend_pixel(x+col,y+row,red,green,blue,coverage);
  }
 }
}

static u32 utf8_next(const u8** cursor){
 const u8* p=*cursor;u32 cp=0,need=0,minimum=0;
 if(!*p)return 0u;
 if(p[0]<0x80u){*cursor=p+1u;return p[0];}
 if(p[0]>=0xC2u&&p[0]<=0xDFu){cp=p[0]&0x1Fu;need=1u;minimum=0x80u;}
 else if(p[0]>=0xE0u&&p[0]<=0xEFu){cp=p[0]&0x0Fu;need=2u;minimum=0x800u;}
 else if(p[0]>=0xF0u&&p[0]<=0xF4u){cp=p[0]&0x07u;need=3u;minimum=0x10000u;}
 else{*cursor=p+1u;return 0xFFFDu;}
 for(u32 i=1u;i<=need;++i){
  if(!p[i]||(p[i]&0xC0u)!=0x80u){*cursor=p+1u;return 0xFFFDu;}
  cp=(cp<<6)|(p[i]&0x3Fu);
 }
 *cursor=p+need+1u;
 if(cp<minimum||cp>0x10FFFFu||(cp>=0xD800u&&cp<=0xDFFFu))return 0xFFFDu;
 return cp;
}
void draw_codepoint(u32 x,u32 y,u32 codepoint,u32 color){
 if(!framebuffer_active||x>framebuffer_width||y>framebuffer_height)return;
 if(codepoint>=128u&&!unicode_font_active())(void)unicode_font_ensure_loaded();
 const u8* glyph=0;u32 glyph_width=0,glyph_height=0,stride=0;
 if(!unicode_font_get_glyph(codepoint,&glyph,&glyph_width,&glyph_height,&stride)){
  draw_char(x,y,codepoint<128u?(char)codepoint:'?',color);return;
 }
 const u8 red=unpack_channel(color,red_size,red_position);
 const u8 green=unpack_channel(color,green_size,green_position);
 const u8 blue=unpack_channel(color,blue_size,blue_position);
 for(u32 row=0;row<12u&&y+row<framebuffer_height;++row){
  u32 sy0=(row*glyph_height)/12u,sy1=((row+1u)*glyph_height)/12u;
  if(sy1<=sy0)sy1=sy0+1u;if(sy1>glyph_height)sy1=glyph_height;
  for(u32 col=0;col<8u&&x+col<framebuffer_width;++col){
   const u32 sx0=(col*glyph_width)/8u,sx1=((col+1u)*glyph_width)/8u;
   u32 covered=0,total=0;
   for(u32 sy=sy0;sy<sy1;++sy)for(u32 sx=sx0;sx<sx1;++sx){
    if(glyph[sy*stride+(sx>>3)]&(0x80u>>(sx&7u)))++covered;
    ++total;
   }
   if(covered&&total)blend_pixel(x+col,y+row,red,green,blue,(u8)((covered*255u)/total));
  }
 }
}
u32 draw_text(u32 x,u32 y,const char* text,u32 color){
 if(!text)return 0u;
 const u32 start_x=x;const u8* cursor=(const u8*)text;
 while(*cursor){
  const u32 cp=utf8_next(&cursor);
  if(cp=='\r')continue;
  if(cp=='\n'){x=start_x;y+=12u;continue;}
  if(x>framebuffer_width||framebuffer_width-x<8u)break;
  draw_codepoint(x,y,cp,color);x+=8u;
 }
 return x>=start_x?x-start_x:0u;
}
u32 palette_color(u8 index){
 static const u8 palette[16][3]={
  {0,0,0},{0,0,170},{0,170,0},{0,170,170},{170,0,0},{170,0,170},{170,85,0},{170,170,170},
  {85,85,85},{85,85,255},{85,255,85},{85,255,255},{255,85,85},{255,85,255},{255,255,85},{255,255,255}
 };
 return pack_rgb(palette[index&15u][0],palette[index&15u][1],palette[index&15u][2]);
}
void draw_background(){
 const u32 start_x=gui_clip_active?gui_clip_left:0u;
 const u32 start_y=gui_clip_active?gui_clip_top:0u;
 const u32 end_x=gui_clip_active?gui_clip_right:framebuffer_width;
 const u32 end_y=gui_clip_active?gui_clip_bottom:framebuffer_height;
 const bool image_background=wallpaper_image_active&&wallpaper_width&&wallpaper_height&&framebuffer_width&&framebuffer_height;
 for(u32 y=start_y;y<end_y;++y){
  const u32 vertical=(y*255u)/(framebuffer_height?framebuffer_height:1u);
  u32 image_row_offset=0u;
  u32 image_x=0u,image_x_remainder=0u;
  if(image_background){
   u32 image_y=(y*wallpaper_height)/framebuffer_height;
   if(image_y>=wallpaper_height)image_y=wallpaper_height-1u;
   image_row_offset=image_y*wallpaper_width*3u;
   const u32 scaled_x=start_x*wallpaper_width;
   image_x=scaled_x/framebuffer_width;
   image_x_remainder=scaled_x%framebuffer_width;
  }
  for(u32 x=start_x;x<end_x;++x){
   if(image_background){
    const u32 sx=image_x<wallpaper_width?image_x:wallpaper_width-1u;
    const u32 offset=image_row_offset+sx*3u;
    put_pixel(x,y,pack_rgb(wallpaper_pixels[offset],wallpaper_pixels[offset+1u],wallpaper_pixels[offset+2u]));
    image_x_remainder+=wallpaper_width;
    while(image_x_remainder>=framebuffer_width){
     image_x_remainder-=framebuffer_width;
     ++image_x;
    }
    continue;
   }
   const u32 center_distance=(x>framebuffer_width/2u?x-framebuffer_width/2u:framebuffer_width/2u-x);
   const u32 glow=framebuffer_width?(18u-(center_distance*18u)/(framebuffer_width/2u+1u)):0u;
   u8 r=(u8)(3u+vertical/9u),g=(u8)(13u+vertical/9u+glow/3u),b=(u8)(37u+vertical/6u+glow);
   if(background_theme==1u){
    r=(u8)(2u+vertical/22u);g=(u8)(7u+vertical/18u);b=(u8)(25u+vertical/3u);
    const u32 star=(x*73856093u)^(y*19349663u)^((x+y)*83492791u);
    if((star%1103u)<3u){r=190u;g=224u;b=255u;}
   }else if(background_theme==2u){
    r=(u8)(18u+vertical/2u);g=(u8)(16u+vertical/5u);b=(u8)(55u+vertical/7u);
    const i32 dx=(i32)x-(i32)(framebuffer_width*3u/4u);
    const i32 dy=(i32)y-(i32)(framebuffer_height*2u/5u);
    if(dx*dx+dy*dy<(i32)(framebuffer_height/9u)*(i32)(framebuffer_height/9u)){
     r=255u;g=190u;b=112u;
    }
    const u32 ridge=framebuffer_height*2u/3u+
        ((x*37u+(x/19u)*23u)%((framebuffer_height/7u)+1u));
    if(y>ridge){r=22u;g=27u;b=53u;}
    else if(y>framebuffer_height*3u/4u){r=39u;g=30u;b=63u;}
   }else if(background_theme==3u){
    r=(u8)(3u+vertical/16u);g=(u8)(22u+vertical/3u);b=(u8)(31u+vertical/7u);
    const u32 ridge=framebuffer_height*3u/5u+
        ((x*29u+(x/31u)*17u)%((framebuffer_height/5u)+1u));
    if(y>ridge){r=5u;g=30u;b=26u;}
    if((x%83u)<5u&&y>framebuffer_height/2u){r=9u;g=54u;b=38u;}
    if((x%83u)<13u&&(x%83u)>4u&&y>framebuffer_height/2u+30u){r=8u;g=43u;b=34u;}
   }else if(background_theme==4u){
    r=(u8)(12u+vertical/12u);g=(u8)(5u+vertical/15u);b=(u8)(31u+vertical/2u);
    if((x%64u)==0u||(y%48u)==0u){r=32u;g=46u;b=91u;}
    if(((x/24u+y/13u)%17u)<2u){r=25u;g=29u;b=76u;}
    if((y+framebuffer_height/3u-(x/5u))%97u<2u){r=40u;g=140u;b=176u;}
   }else if(background_theme==5u){
    r=(u8)(2u+vertical/18u);g=(u8)(28u+vertical/3u);b=(u8)(55u+vertical/2u);
    const u32 wave=(y+(x/3u)+(x/17u)*5u)%53u;
    if(wave<3u){r=20u;g=104u;b=143u;}
   }else if(background_theme==6u){
    r=(u8)(8u+vertical/12u);g=(u8)(14u+vertical/5u);b=(u8)(34u+vertical/5u);
    const u32 aurora=(x*3u+y*5u+(x/11u)*7u)%127u;
    if(aurora<10u){r=36u;g=112u;b=112u;}
    else if(aurora<19u){r=28u;g=70u;b=103u;}
   }else if(background_theme==7u){
    r=(u8)(54u+vertical/2u);g=(u8)(28u+vertical/3u);b=(u8)(24u+vertical/7u);
    const u32 dune=framebuffer_height*2u/3u+((x*13u+(x/23u)*19u)%(framebuffer_height/6u+1u));
    if(y>dune){r=126u;g=70u;b=40u;}
    if(y>dune+12u){r=163u;g=96u;b=52u;}
   }else if(background_theme==8u){
    r=(u8)(18u+vertical/10u);g=(u8)(23u+vertical/10u);b=(u8)(34u+vertical/8u);
    if(((x/18u+y/18u)&1u)==0u){r=24u;g=31u;b=44u;}
    if((x%18u)==0u||(y%18u)==0u){r=47u;g=58u;b=75u;}
   }else if(background_theme==9u){
    r=(u8)(1u+vertical/20u);g=(u8)(15u+vertical/2u);b=(u8)(6u+vertical/20u);
    if(((x*17u+y*31u+(x/9u)*7u)%97u)<5u){r=38u;g=224u;b=90u;}
   }else if(background_theme==10u){
    r=(u8)(33u+vertical/3u);g=(u8)(5u+vertical/12u);b=(u8)(7u+vertical/20u);
    if(((x*7u+y*11u)%113u)<3u){r=226u;g=91u;b=35u;}
   }else if(background_theme==11u){
    r=(u8)(12u+vertical/15u);g=(u8)(31u+vertical/8u);b=(u8)(62u+vertical/3u);
    if((x%46u)<2u||(y%46u)<2u){r=53u;g=91u;b=133u;}
   }
   put_pixel(x,y,pack_rgb(r,g,b));
  }
 }
}
void draw_terminal_frame(){
 draw_background();
 if(!terminal_visible)return;
 const u32 white=pack_rgb(222u,241u,255u),cyan=pack_rgb(80u,190u,255u),muted=pack_rgb(126u,177u,214u);
 blend_rect(panel_x-4u,panel_y-4u,panel_width+8u,panel_height+8u,0u,0u,8u,105u);
 blend_rect(panel_x,panel_y,panel_width,panel_height,10u,32u,59u,214u);
 blend_rect(panel_x+1u,panel_y+1u,panel_width-2u,34u,20u,72u,118u,220u);
 blend_rect(panel_x,panel_y,panel_width,2u,48u,166u,255u,235u);
 blend_rect(panel_x,panel_y+panel_height-2u,panel_width,2u,38u,137u,220u,190u);
 blend_rect(panel_x,panel_y,2u,panel_height,38u,137u,220u,165u);
 blend_rect(panel_x+panel_width-2u,panel_y,2u,panel_height,38u,137u,220u,165u);
 draw_text(panel_x+20u,panel_y+13u,"KIX OS  /  TERMINAL",white);
 const u32 close_x=panel_x+panel_width-25u;
 fill_rect(close_x,panel_y+7u,18u,18u,pack_rgb(166u,61u,79u));
 draw_text(close_x+5u,panel_y+10u,"X",white);
 const char* status="RING 0  |  X86";
 const u32 status_width=14u*8u;
 if(panel_width>status_width+50u)draw_text(panel_x+panel_width-status_width-36u,panel_y+13u,status,muted);
 draw_text(panel_x+20u,panel_y+panel_height-22u,"KIX SYSTEM CONSOLE",muted);
 draw_text(panel_x+panel_width-126u,panel_y+panel_height-22u,"READY",cyan);
}
void render_cell(u32 column,u32 row){
 if(column>=terminal_columns||row>=terminal_rows)return;
 if(framebuffer_active&&!terminal_visible)return;
 const Cell& cell=cells[row*MAX_COLUMNS+column];
 if(framebuffer_active){
  const u32 x=body_x+column*8u,y=body_y+row*12u;
  if(window_region_covered(x,y,8u,12u))return;
  fill_rect(x,y,8u,12u,pack_rgb(9u,27u,49u));
  if(cell.character!=' ')draw_codepoint(x,y,cell.character,palette_color(cell.color&15u));
 }else{
  VGA_MEMORY[row*VGA_WIDTH+column]=make_cell(cell.character<128u?(u8)cell.character:(u8)'?',cell.color);
 }
}
void render_cursor();
void render_body(){
 for(u32 row=0;row<terminal_rows;++row)for(u32 col=0;col<terminal_columns;++col)render_cell(col,row);
 render_cursor();
}
void render_body_region(u32 left,u32 top,u32 right,u32 bottom){
 if(!framebuffer_active||!terminal_visible||right<=body_x||bottom<=body_y||
    left>=body_x+terminal_columns*8u||top>=body_y+terminal_rows*12u)return;
 u32 first_column=left>body_x?(left-body_x)/8u:0u;
 u32 first_row=top>body_y?(top-body_y)/12u:0u;
 u32 end_column=right>body_x?(right-body_x+7u)/8u:0u;
 u32 end_row=bottom>body_y?(bottom-body_y+11u)/12u:0u;
 if(end_column>terminal_columns)end_column=terminal_columns;
 if(end_row>terminal_rows)end_row=terminal_rows;
 for(u32 row=first_row;row<end_row;++row)
  for(u32 col=first_column;col<end_column;++col)render_cell(col,row);
 render_cursor();
}
void render_cursor(){
 if(!framebuffer_active||!terminal_visible||cursor_x>=terminal_columns||cursor_y>=terminal_rows)return;
 const u32 x=body_x+cursor_x*8u,y=body_y+cursor_y*12u+10u;
 if(window_region_covered(x,y,8u,2u))return;
 blend_rect(x,y,8u,2u,70u,210u,255u,235u);
}
void scroll_if_needed(){
 if(cursor_y<terminal_rows)return;
 for(u32 row=1;row<terminal_rows;++row)
  for(u32 col=0;col<terminal_columns;++col)cells[(row-1u)*MAX_COLUMNS+col]=cells[row*MAX_COLUMNS+col];
 for(u32 col=0;col<terminal_columns;++col)cells[(terminal_rows-1u)*MAX_COLUMNS+col]={' ',terminal_color};
 cursor_y=terminal_rows-1u;render_body();
 if(framebuffer_active)flush_rect(body_x,body_y,terminal_columns*8u,terminal_rows*12u);
}
}


void console_init(){
 framebuffer_active=false;framebuffer=0;framebuffer_device=0;framebuffer_backbuffer=0;cursor_x=cursor_y=0;
 terminal_columns=VGA_WIDTH;terminal_rows=VGA_HEIGHT;terminal_color=0x0Bu;
 console_clear();
}
bool console_enable_framebuffer(u32 multiboot_info_address){
 if(!multiboot_info_address||!paging_is_enabled()){
  console_write_line("GUI: paging or Multiboot info unavailable; using VGA fallback.");
  return false;
 }
 const u8* info=(const u8*)multiboot_info_address;
 const u32 flags=read_le32(info);
 if(!(flags&(1u<<12))){
  console_write_line("GUI: bootloader supplied no framebuffer; using VGA fallback.");
  return false;
 }
 const u32 fb_low=read_le32(info+88u),fb_high=read_le32(info+92u);
 const u32 pitch=read_le32(info+96u),width=read_le32(info+100u),height=read_le32(info+104u);
 const u8 bpp=info[108u],type=info[109u];
 if(fb_high||!fb_low||!width||!height||(bpp!=16u&&bpp!=24u&&bpp!=32u)||type!=1u||width>4096u||height>2160u||pitch<width*(u32)(bpp/8u)){
  console_write("GUI FB: width=");console_write_number(width);
  console_write(" height=");console_write_number(height);
  console_write(" pitch=");console_write_number(pitch);
  console_write(" bpp=");console_write_number(bpp);
  console_write(" type=");console_write_number(type);
  console_write(" addr=");console_write_hex(fb_low);
  console_write_line("");
  console_write_line("GUI: unsupported framebuffer format; using VGA fallback.");
  return false;
 }
 const u64 bytes=(u64)pitch*height;
 if(!bytes||bytes>0x00400000ull){
  console_write_line("GUI: framebuffer is larger than the safe mapping window.");
  return false;
 }
 u32 mapped=0;
 if(!paging_map_mmio(fb_low,(u32)bytes,&mapped)){
  console_write_line("GUI: framebuffer mapping failed; using VGA fallback.");
  return false;
 }
 framebuffer=(volatile u8*)mapped;framebuffer_device=(volatile u8*)mapped;framebuffer_width=width;framebuffer_height=height;framebuffer_pitch=pitch;framebuffer_bpp=bpp;
 red_position=info[112u];red_size=info[113u];green_position=info[114u];green_size=info[115u];blue_position=info[116u];blue_size=info[117u];
 if(red_size==0u&&green_size==0u&&blue_size==0u){
  // Some legacy VBE implementations omit the masks although they report RGB.
  if(bpp==16u){red_position=11u;red_size=5u;green_position=5u;green_size=6u;blue_position=0u;blue_size=5u;}
  else{red_position=16u;red_size=8u;green_position=8u;green_size=8u;blue_position=0u;blue_size=8u;}
 }
 console_write("GUI RGB masks: R=");console_write_number(red_position);console_put_char('+');console_write_number(red_size);
 console_write(" G=");console_write_number(green_position);console_put_char('+');console_write_number(green_size);
 console_write(" B=");console_write_number(blue_position);console_put_char('+');console_write_number(blue_size);
 console_write_line("");
 if(red_size==0u||green_size==0u||blue_size==0u||red_size>8u||green_size>8u||blue_size>8u||
    (u32)red_position+red_size>bpp||(u32)green_position+green_size>bpp||(u32)blue_position+blue_size>bpp){
  console_write_line("GUI: invalid RGB masks; using VGA fallback.");
  framebuffer=0;framebuffer_device=0;framebuffer_active=false;return false;
 }
 framebuffer_backbuffer=(u8*)kmalloc((u32)bytes);
 if(framebuffer_backbuffer){
  framebuffer=(volatile u8*)framebuffer_backbuffer;
  console_write_line("GUI: off-screen backbuffer enabled.");
 }else{
  framebuffer=framebuffer_device;
  console_write_line("GUI: direct framebuffer fallback (backbuffer allocation failed).");
 }
 framebuffer_active=true;mouse_x=framebuffer_width/2u;mouse_y=framebuffer_height/2u;
 panel_width=(framebuffer_width*88u)/100u;panel_height=(framebuffer_height*82u)/100u;
 if(panel_width>1120u)panel_width=1120u;if(panel_height>820u)panel_height=820u;
 if(panel_width<320u||panel_height<180u){framebuffer_active=false;framebuffer=0;return false;}
 panel_x=(framebuffer_width-panel_width)/2u;panel_y=(framebuffer_height-panel_height)/2u;
 body_x=panel_x+20u;body_y=panel_y+52u;body_width=panel_width-40u;body_height=panel_height-80u;
 terminal_columns=body_width/8u;terminal_rows=body_height/12u;
 if(terminal_columns>MAX_COLUMNS)terminal_columns=MAX_COLUMNS;if(terminal_rows>MAX_ROWS)terminal_rows=MAX_ROWS;
 if(!terminal_columns||!terminal_rows){framebuffer_active=false;framebuffer=0;return false;}
 cursor_x=cursor_y=0;
 for(u32 i=0;i<MAX_COLUMNS*MAX_ROWS;++i)cells[i]={' ',terminal_color};
 draw_terminal_frame();render_body();console_gui_draw_taskbar();flush_full();
 console_write("GUI: VBE RGB");console_write_number(bpp);console_write_line("-bit framebuffer active; translucent terminal ready.");
 console_write("KIX_DISPLAY_RESOLUTION:");console_write_number(framebuffer_width);console_put_char('x');console_write_number(framebuffer_height);
 if(framebuffer_width>=1280u&&framebuffer_height>=720u)console_write_line(" KIX_DISPLAY_720P_PASS");
 else console_write_line(" KIX_DISPLAY_FALLBACK: 1280x720 VBE mode unavailable");
 return true;
}
void console_clear(){
 mouse_pointer_restore();cursor_x=cursor_y=0;
 for(u32 i=0;i<MAX_COLUMNS*MAX_ROWS;++i)cells[i]={' ',terminal_color};
 if(framebuffer_active){draw_terminal_frame();render_body();render_cursor();flush_full();window_render_all();}
 else for(u32 i=0;i<VGA_WIDTH*VGA_HEIGHT;++i)VGA_MEMORY[i]=make_cell(' ',terminal_color);
 update_hardware_cursor();mouse_pointer_draw();
}
static void console_put_codepoint(u32 value){
 const u32 old_x=cursor_x,old_y=cursor_y;
 mouse_pointer_restore();
 if(framebuffer_active)render_cell(cursor_x,cursor_y);
 outb(0x00E9u,value<128u?(u8)value:(u8)'?');
 if(value=='\n'){cursor_x=0;++cursor_y;}
 else if(value=='\r'){cursor_x=0;}
 else if(value=='\t'){const u32 next_tab=(cursor_x+4u)&~3u;while(cursor_x<next_tab)console_put_codepoint(' ');return;}
 else if(value=='\b'){console_backspace();return;}
 else{
  if(cursor_x<terminal_columns&&cursor_y<terminal_rows){
   Cell& cell=cells[cursor_y*MAX_COLUMNS+cursor_x];cell.character=value;cell.color=terminal_color;render_cell(cursor_x,cursor_y);
  }
  ++cursor_x;if(cursor_x>=terminal_columns){cursor_x=0;++cursor_y;}
 }
 scroll_if_needed();render_cursor();update_hardware_cursor();
 if(framebuffer_active){
  flush_rect(body_x+old_x*8u,body_y+old_y*12u,8u,12u);
  if(cursor_x<terminal_columns&&cursor_y<terminal_rows)
   flush_rect(body_x+cursor_x*8u,body_y+cursor_y*12u,8u,12u);
 }
 mouse_pointer_draw();
}
void console_put_char(char value){
 const u8 byte=(u8)value;
 if(!utf8_stream_remaining){
  if(byte<0x80u){console_put_codepoint(byte);return;}
  if(byte>=0xC2u&&byte<=0xDFu){utf8_stream_codepoint=byte&0x1Fu;utf8_stream_minimum=0x80u;utf8_stream_remaining=1u;return;}
  if(byte>=0xE0u&&byte<=0xEFu){utf8_stream_codepoint=byte&0x0Fu;utf8_stream_minimum=0x800u;utf8_stream_remaining=2u;return;}
  if(byte>=0xF0u&&byte<=0xF4u){utf8_stream_codepoint=byte&0x07u;utf8_stream_minimum=0x10000u;utf8_stream_remaining=3u;return;}
  console_put_codepoint(0xFFFDu);return;
 }
 if((byte&0xC0u)!=0x80u){
  utf8_stream_remaining=0u;console_put_codepoint(0xFFFDu);
  console_put_char(value);return;
 }
 utf8_stream_codepoint=(utf8_stream_codepoint<<6)|(byte&0x3Fu);
 --utf8_stream_remaining;
 if(!utf8_stream_remaining){
  const u32 cp=utf8_stream_codepoint;
  if(cp<utf8_stream_minimum||cp>0x10FFFFu||(cp>=0xD800u&&cp<=0xDFFFu))
   console_put_codepoint(0xFFFDu);
  else console_put_codepoint(cp);
  utf8_stream_codepoint=utf8_stream_minimum=0u;
 }
}
void console_backspace(){
 const u32 old_x=cursor_x,old_y=cursor_y;
 mouse_pointer_restore();
 if(cursor_x==0u){if(cursor_y==0u){render_cursor();mouse_pointer_draw();return;}--cursor_y;cursor_x=terminal_columns-1u;}
 else --cursor_x;
 cells[cursor_y*MAX_COLUMNS+cursor_x]={' ',terminal_color};
 render_cell(cursor_x,cursor_y);render_cursor();update_hardware_cursor();
 if(framebuffer_active){
  flush_rect(body_x+old_x*8u,body_y+old_y*12u,8u,12u);
  flush_rect(body_x+cursor_x*8u,body_y+cursor_y*12u,8u,12u);
 }
 mouse_pointer_draw();
}
void console_write_number(u32 value){
 char digits[11];u32 count=0;if(!value){console_put_char('0');return;}
 while(value&&count<sizeof(digits)){digits[count++]=(char)('0'+value%10u);value/=10u;}
 while(count)console_put_char(digits[--count]);
}
void console_write_hex(u32 value){
 const char digits[]="0123456789ABCDEF";console_write("0x");
 for(i32 shift=28;shift>=0;shift-=4)console_put_char(digits[(value>>(u32)shift)&15u]);
}
void console_write(const char* text){
 if(utf8_stream_remaining){utf8_stream_remaining=0u;console_put_codepoint(0xFFFDu);}
 if(!text)return;
 const u8* cursor=(const u8*)text;
 while(*cursor)console_put_codepoint(utf8_next(&cursor));
}
void console_write_line(const char* text){console_write(text);console_put_char('\n');}
void console_set_color(u8 color){terminal_color=color;}
void console_set_cursor(u32 x,u32 y){
 mouse_pointer_restore();
 if(x>=terminal_columns)x=terminal_columns-1u;if(y>=terminal_rows)y=terminal_rows-1u;
 const u32 old_x=cursor_x,old_y=cursor_y;
 if(framebuffer_active)render_cell(cursor_x,cursor_y);
 cursor_x=x;cursor_y=y;render_cursor();update_hardware_cursor();
 if(framebuffer_active){
  flush_rect(body_x+old_x*8u,body_y+old_y*12u,8u,12u);
  flush_rect(body_x+cursor_x*8u,body_y+cursor_y*12u,8u,12u);
 }
 mouse_pointer_draw();
}
void console_get_cursor(u32* x,u32* y){if(x)*x=cursor_x;if(y)*y=cursor_y;}
void console_fill_row(u32 row,char value){
 if(row>=terminal_rows)return;
 mouse_pointer_restore();
 for(u32 col=0;col<terminal_columns;++col)cells[row*MAX_COLUMNS+col]={(u8)value,terminal_color};
 for(u32 col=0;col<terminal_columns;++col)render_cell(col,row);
 render_cursor();
 if(framebuffer_active)flush_rect(body_x,body_y+row*12u,terminal_columns*8u,12u);
 mouse_pointer_draw();
}

void console_mouse_update(i32 dx,i32 dy,u8 buttons){
 if(!framebuffer_active)return;
 mouse_pointer_restore();
 if(dx>48)dx=48;if(dx< -48)dx=-48;if(dy>48)dy=48;if(dy< -48)dy=-48;
 if(dx>4||dx< -4)dx+=dx/3;if(dy>4||dy< -4)dy+=dy/3;
 i32 next_x=(i32)mouse_x+dx,next_y=(i32)mouse_y+dy;
 if(next_x<0)next_x=0;if(next_y<0)next_y=0;
 if(next_x>=(i32)framebuffer_width)next_x=(i32)framebuffer_width-1;
 if(next_y>=(i32)framebuffer_height)next_y=(i32)framebuffer_height-1;
 mouse_x=(u32)next_x;mouse_y=(u32)next_y;
 const bool window_consumed=window_mouse_update(mouse_x,mouse_y,dx,dy,buttons);
 if(window_consumed){previous_mouse_buttons=buttons;mouse_pointer_draw();return;}
 if(window_taskbar_mouse_update(mouse_x,mouse_y,buttons)){previous_mouse_buttons=buttons;mouse_pointer_draw();return;}
 const bool pressed=(buttons&1u)!=0;
 const bool just_pressed=pressed&&((previous_mouse_buttons&1u)==0);
 const u32 taskbar_top=framebuffer_height>TASKBAR_HEIGHT?framebuffer_height-TASKBAR_HEIGHT:0u;
 if(just_pressed&&mouse_y>=taskbar_top){
  previous_mouse_buttons=buttons;
  if(mouse_x<82u){
   (void)window_open_app(WINDOW_APP_LAUNCHER,"");
  }else if(mouse_x<210u){
   terminal_visible=true;
   window_clear_focus();
  }
  console_gui_redraw_region(0u,0u,framebuffer_width,framebuffer_height);
  mouse_pointer_draw();
  return;
 }
 if(just_pressed&&terminal_visible&&mouse_x>=panel_x+panel_width-29u&&
    mouse_y>=panel_y+5u&&mouse_y<panel_y+31u){
  terminal_visible=false;terminal_dragging=false;previous_mouse_buttons=buttons;
  console_gui_redraw_region(0u,0u,framebuffer_width,framebuffer_height);
  mouse_pointer_draw();
  return;
 }
 if(just_pressed&&terminal_visible&&mouse_x>=panel_x&&mouse_x<panel_x+panel_width&&
    mouse_y>=panel_y&&mouse_y<panel_y+36u){
  terminal_dragging=true;drag_offset_x=mouse_x-panel_x;drag_offset_y=mouse_y-panel_y;
 }else if(!pressed)terminal_dragging=false;
 previous_mouse_buttons=buttons;
 if(terminal_dragging&&pressed&&(dx||dy)){
  i32 x=(i32)mouse_x-(i32)drag_offset_x,y=(i32)mouse_y-(i32)drag_offset_y;
  const i32 desktop_height=(i32)framebuffer_height-(i32)TASKBAR_HEIGHT;
  if(x<0)x=0;if(y<0)y=0;
  if((u32)x+panel_width>framebuffer_width)x=(i32)(framebuffer_width-panel_width);
  if(y+(i32)panel_height>desktop_height)y=desktop_height-(i32)panel_height;
  if(y<0)y=0;
  if((u32)x!=panel_x||(u32)y!=panel_y){
   panel_x=(u32)x;panel_y=(u32)y;body_x=panel_x+20u;body_y=panel_y+52u;
   draw_terminal_frame();render_body();console_gui_draw_taskbar();flush_full();window_render_all();
  }
 }
 mouse_pointer_draw();
}

void console_gui_draw_taskbar(){
 if(!framebuffer_active)return;
 const u32 y=framebuffer_height>TASKBAR_HEIGHT?framebuffer_height-TASKBAR_HEIGHT:0u;
 fill_rect(0u,y,framebuffer_width,TASKBAR_HEIGHT,pack_rgb(4u,13u,25u));
 fill_rect(0u,y,framebuffer_width,1u,pack_rgb(43u,121u,166u));
 fill_rect(10u,y+5u,66u,24u,pack_rgb(27u,78u,114u));
 draw_text(24u,y+12u,"Apps",pack_rgb(235u,246u,255u));
 fill_rect(84u,y+5u,116u,24u,pack_rgb(terminal_visible?31u:20u,terminal_visible?111u:58u,terminal_visible?150u:82u));
 draw_text(99u,y+12u,"Terminal",pack_rgb(245u,250u,255u));
 if(framebuffer_width>620u)draw_text(framebuffer_width-270u,y+12u,"KIX OS  |  32-bit",pack_rgb(130u,176u,207u));
 window_taskbar_draw();
 char clock_text[9];make_clock_text(clock_text);
 const u32 clock_x=framebuffer_width>100u?framebuffer_width-82u:8u;
 fill_rect(clock_x-2u,y+3u,82u,27u,pack_rgb(8u,24u,38u));
 draw_text(clock_x,y+12u,clock_text,pack_rgb(205u,232u,248u));
 flush_if_unclipped(0u,y,framebuffer_width,TASKBAR_HEIGHT);
}
void console_gui_clock_update(){
 if(!framebuffer_active)return;
 static u32 last_probe=0xFFFFFFFFu;
 static char last_text[9]="";
 const u32 now=service_uptime_ticks();
 if(last_probe!=0xFFFFFFFFu&&now-last_probe<10u)return;
 last_probe=now;
 char current[9];make_clock_text(current);
 bool same=true;for(u32 i=0;i<9u;++i)if(current[i]!=last_text[i]){same=false;break;}
 if(same)return;
 for(u32 i=0;i<9u;++i)last_text[i]=current[i];
 const u32 y=framebuffer_height>TASKBAR_HEIGHT?framebuffer_height-TASKBAR_HEIGHT:0u;
 const u32 x=framebuffer_width>100u?framebuffer_width-82u:8u;
 fill_rect(x-2u,y+3u,82u,27u,pack_rgb(8u,24u,38u));
 draw_text(x,y+12u,current,pack_rgb(205u,232u,248u));
 flush_if_unclipped(x-2u,y+3u,82u,27u);
}
void console_gui_terminal_set_visible(bool visible){
 if(terminal_visible==visible)return;
 terminal_visible=visible;
 if(framebuffer_active)console_gui_redraw_region(0u,0u,framebuffer_width,framebuffer_height);
}
bool console_gui_terminal_visible(){return terminal_visible;}

bool console_gui_available(){return framebuffer_active;}
u32 console_gui_screen_width(){return framebuffer_active?framebuffer_width:0u;}
u32 console_gui_screen_height(){return framebuffer_active?framebuffer_height:0u;}
void console_gui_fill_rect(u32 x,u32 y,u32 width,u32 height,u32 rgb){
 if(!framebuffer_active)return;
 fill_rect(x,y,width,height,pack_rgb((u8)(rgb>>16),(u8)(rgb>>8),(u8)rgb));
 flush_if_unclipped(x,y,width,height);
}
void console_gui_blend_rect(u32 x,u32 y,u32 width,u32 height,u32 rgb,u8 alpha){
 if(!framebuffer_active)return;
 blend_rect(x,y,width,height,(u8)(rgb>>16),(u8)(rgb>>8),(u8)rgb,alpha);
 flush_if_unclipped(x,y,width,height);
}
void console_gui_draw_text(u32 x,u32 y,const char* text,u32 rgb){
 if(!framebuffer_active||!text)return;
 const u32 width=draw_text(x,y,text,pack_rgb((u8)(rgb>>16),(u8)(rgb>>8),(u8)rgb));
 flush_if_unclipped(x,y,width,12u);
}
void console_gui_draw_char(u32 x,u32 y,char value,u32 rgb){
 if(!framebuffer_active)return;
 draw_char(x,y,value,pack_rgb((u8)(rgb>>16),(u8)(rgb>>8),(u8)rgb));
 flush_if_unclipped(x,y,8u,12u);
}

void console_gui_blit_rgb24_scaled(u32 x, u32 y, u32 width, u32 height,
    const u8* source, u32 source_width, u32 source_height) {
 if(!framebuffer_active||!source||!width||!height||!source_width||!source_height)return;
 const u32 source_x_step=source_width/width;
 const u32 source_x_step_remainder=source_width%width;
 const u32 source_y_step=source_height/height;
 const u32 source_y_step_remainder=source_height%height;
 u32 source_y=0u,source_y_remainder=0u;
 for(u32 row=0;row<height;++row){
  const u8* input=source+source_y*source_width*3u;
  u32 source_x=0u,source_x_remainder=0u;
  for(u32 col=0;col<width;++col){
   const u32 offset=source_x*3u;
   put_pixel(x+col,y+row,pack_rgb(input[offset],input[offset+1u],input[offset+2u]));
   source_x+=source_x_step;
   source_x_remainder+=source_x_step_remainder;
   if(source_x_remainder>=width){source_x_remainder-=width;++source_x;}
  }
  source_y+=source_y_step;
  source_y_remainder+=source_y_step_remainder;
  if(source_y_remainder>=height){source_y_remainder-=height;++source_y;}
 }
 flush_if_unclipped(x,y,width,height);
}
void console_gui_blit_rgb24_scaled_clipped(u32 x, u32 y, u32 width, u32 height,
    const u8* source, u32 source_width, u32 source_height,
    u32 clip_x, u32 clip_y, u32 clip_width, u32 clip_height) {
 if(!framebuffer_active||!source||!width||!height||
    !source_width||!source_height||!clip_width||!clip_height||
    x>=framebuffer_width||y>=framebuffer_height||
    clip_x>=framebuffer_width||clip_y>=framebuffer_height)return;
 if(width>framebuffer_width-x)width=framebuffer_width-x;
 if(height>framebuffer_height-y)height=framebuffer_height-y;
 if(clip_width>framebuffer_width-clip_x)clip_width=framebuffer_width-clip_x;
 if(clip_height>framebuffer_height-clip_y)clip_height=framebuffer_height-clip_y;
 const u32 right_edge=x+width;
 const u32 bottom_edge=y+height;
 const u32 clip_right=clip_x+clip_width;
 const u32 clip_bottom=clip_y+clip_height;
 const u32 left=x>clip_x?x:clip_x;
 const u32 top=y>clip_y?y:clip_y;
 const u32 right=right_edge<clip_right?right_edge:clip_right;
 const u32 bottom=bottom_edge<clip_bottom?bottom_edge:clip_bottom;
 if(right<=left||bottom<=top)return;
 const u32 source_x_offset=left-x;
 const u32 source_x_numerator=source_x_offset*source_width;
 const u32 initial_source_x=source_x_numerator/width;
 const u32 initial_source_x_remainder=source_x_numerator%width;
 const u32 source_x_step=source_width/width;
 const u32 source_x_step_remainder=source_width%width;
 const u32 source_y_offset=top-y;
 const u32 source_y_numerator=source_y_offset*source_height;
 u32 source_y=source_y_numerator/height;
 u32 source_y_remainder=source_y_numerator%height;
 const u32 source_y_step=source_height/height;
 const u32 source_y_step_remainder=source_height%height;
 for(u32 row=top;row<bottom;++row){
  const u8* input=source+source_y*source_width*3u;
  u32 source_x=initial_source_x;
  u32 source_x_remainder=initial_source_x_remainder;
  for(u32 col=left;col<right;++col){
   const u32 offset=source_x*3u;
   put_pixel(col,row,pack_rgb(input[offset],input[offset+1u],input[offset+2u]));
   source_x+=source_x_step;
   source_x_remainder+=source_x_step_remainder;
   if(source_x_remainder>=width){source_x_remainder-=width;++source_x;}
  }
  source_y+=source_y_step;
  source_y_remainder+=source_y_step_remainder;
  if(source_y_remainder>=height){source_y_remainder-=height;++source_y;}
 }
 flush_rect(left,top,right-left,bottom-top);
}
void console_gui_blit_rgb24_region(u32 x, u32 y, const u8* source,
    u32 source_width, u32 source_height, u32 source_x, u32 source_y,
    u32 region_width, u32 region_height, u32 scale) {
 if(!framebuffer_active||!source||!source_width||!source_height||
    !region_width||!region_height||!scale||
    source_x>=source_width||source_y>=source_height)return;
 if(region_width>source_width-source_x)region_width=source_width-source_x;
 if(region_height>source_height-source_y)region_height=source_height-source_y;
 for(u32 row=0;row<region_height;++row){
  const u8* input=source+((source_y+row)*source_width+source_x)*3u;
  for(u32 col=0;col<region_width;++col){
   const u32 offset=col*3u;
   const u32 color=pack_rgb(input[offset],input[offset+1u],input[offset+2u]);
   const u32 target_x=x+col*scale,target_y=y+row*scale;
   for(u32 py=0;py<scale;++py)
    for(u32 px=0;px<scale;++px)
     put_pixel(target_x+px,target_y+py,color);
  }
 }
 flush_if_unclipped(x,y,region_width*scale,region_height*scale);
}

void console_gui_redraw(){
 if(!framebuffer_active)return;
 console_gui_redraw_region(0u,0u,framebuffer_width,framebuffer_height);
}

void console_gui_begin_window_update(u32 x,u32 y,u32 width,u32 height){
 if(!framebuffer_active||!width||!height)return;
 mouse_pointer_restore();
 if(x>=framebuffer_width||y>=framebuffer_height){
  gui_clip_left=gui_clip_top=gui_clip_right=gui_clip_bottom=0;
 }else{
  if(width>framebuffer_width-x)width=framebuffer_width-x;
  if(height>framebuffer_height-y)height=framebuffer_height-y;
  gui_clip_left=x;gui_clip_top=y;gui_clip_right=x+width;gui_clip_bottom=y+height;
 }
 gui_clip_active=true;
}
void console_gui_end_window_update(){
 if(!framebuffer_active)return;
 const u32 left=gui_clip_left,top=gui_clip_top;
 const u32 width=gui_clip_right>left?gui_clip_right-left:0u;
 const u32 height=gui_clip_bottom>top?gui_clip_bottom-top:0u;
 gui_clip_active=false;
 flush_rect(left,top,width,height);
 mouse_pointer_draw();
}

void console_gui_redraw_region(u32 x,u32 y,u32 width,u32 height){
 if(!framebuffer_active||!width||!height||x>=framebuffer_width||y>=framebuffer_height)return;
 if(width>framebuffer_width-x)width=framebuffer_width-x;
 if(height>framebuffer_height-y)height=framebuffer_height-y;
 mouse_pointer_restore();
 gui_clip_left=x;gui_clip_top=y;gui_clip_right=x+width;gui_clip_bottom=y+height;
 gui_clip_active=true;
 draw_terminal_frame();
 render_body_region(x,y,x+width,y+height);
 window_render_region(x,y,width,height);
 console_gui_draw_taskbar();
 gui_clip_active=false;
 flush_rect(x,y,width,height);
 mouse_pointer_draw();
}
u32 console_gui_wallpaper_theme(){return background_theme;}
bool console_gui_wallpaper_has_image(){return wallpaper_image_active;}
void console_gui_set_wallpaper_theme(u32 theme){
 background_theme=theme<12u?theme:0u;
 wallpaper_image_active=false;wallpaper_width=wallpaper_height=0u;
 if(framebuffer_active)console_gui_redraw_region(0u,0u,framebuffer_width,framebuffer_height);
}
void console_gui_set_wallpaper_image(const u8* rgb,u32 width,u32 height){
 if(!rgb||!width||!height||width>WALLPAPER_MAX_WIDTH||height>WALLPAPER_MAX_HEIGHT)return;
 const u32 bytes=width*height*3u;
 for(u32 i=0;i<bytes;++i)wallpaper_pixels[i]=rgb[i];
 wallpaper_width=width;wallpaper_height=height;wallpaper_image_active=true;
 if(framebuffer_active)console_gui_redraw_region(0u,0u,framebuffer_width,framebuffer_height);
}

