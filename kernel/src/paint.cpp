#include "paint.hpp"
#include "console.hpp"
#include "filesystem.hpp"
#include "font8x8.hpp"

namespace {
const u32 CANVAS_WIDTH = 320u;
const u32 CANVAS_HEIGHT = 180u;
const u32 CANVAS_PIXELS = CANVAS_WIDTH * CANVAS_HEIGHT;
const u32 CANVAS_BYTES = CANVAS_PIXELS * 3u;
const u32 PNG_RAW_BYTES = (CANVAS_WIDTH * 4u + 1u) * CANVAS_HEIGHT;
const u32 PNG_BUFFER_BYTES = 231000u;
u8 canvas[CANVAS_BYTES], undo_canvas[CANVAS_BYTES], redo_canvas[CANVAS_BYTES];
u8 canvas_alpha[CANVAS_PIXELS], undo_alpha[CANVAS_PIXELS], redo_alpha[CANVAS_PIXELS];
u8 display_canvas[CANVAS_BYTES], png_raw[PNG_RAW_BYTES], png_file[PNG_BUFFER_BYTES];
u32 flood_queue[CANVAS_PIXELS];
u32 app_x=0,app_y=0,app_width=0,app_height=0;
bool undo_available = false;
bool redo_available = false;
bool active = false;
bool drawing = false;
bool previous_left = false;
u32 canvas_x = 0, canvas_y = 0, canvas_scale = 1;
u32 palette_x = 0, palette_y = 0;
u32 brush_size = 4;
u32 selected_color = 0;
u32 tool = 0;
u32 last_x = 0, last_y = 0;
u32 stroke_start_x = 0, stroke_start_y = 0;
u32 preview_left = 0, preview_top = 0, preview_right = 0, preview_bottom = 0;
bool preview_valid = false;
bool transparent_background = false;
u32 text_cursor_x = 0, text_cursor_y = 0;
u32 spray_rng = 0x4B495853u;
char status[72];

const u32 PALETTE_COUNT = 16u;
const u32 palette[PALETTE_COUNT] = {
    0x101820u,0xFFFFFFFFu,0xE34B4Bu,0x35B36Au,
    0x3687E8u,0xF1C644u,0xA66BE0u,0x808B98u,
    0x000000u,0xFFFFFFu,0x8B4513u,0xF28C28u,
    0x00B7A8u,0xFF69B4u,0x5A4FCFu,0xB6C7D6u
};

void set_status(const char* message) {
    u32 i = 0;
    while (message && message[i] && i + 1u < sizeof(status)) {
        status[i] = message[i];
        ++i;
    }
    status[i] = '\0';
}

void copy_canvas(u8* destination, const u8* source) { for (u32 i=0;i<CANVAS_BYTES;++i) destination[i]=source[i]; }
void copy_alpha(u8* destination, const u8* source) { for (u32 i=0;i<CANVAS_PIXELS;++i) destination[i]=source[i]; }
void save_undo_snapshot() {
    copy_canvas(undo_canvas, canvas); copy_alpha(undo_alpha, canvas_alpha);
    undo_available = true; redo_available = false;
}

void fill_canvas(u32 rgb) {
    const u8 r = (u8)(rgb >> 16);
    const u8 g = (u8)(rgb >> 8);
    const u8 b = (u8)rgb;
    for (u32 i = 0; i < CANVAS_WIDTH * CANVAS_HEIGHT; ++i) {
        canvas[i*3u]=r; canvas[i*3u+1u]=g; canvas[i*3u+2u]=b; canvas_alpha[i]=255u;
    }
}
void blit_dirty(u32 left,u32 top,u32 right,u32 bottom) {
    if(right<=left||bottom<=top)return;
    for(u32 y=top;y<bottom;++y)for(u32 x=left;x<right;++x){
        const u32 pixel=y*CANVAS_WIDTH+x,offset=pixel*3u;
        const bool transparent=transparent_background&&canvas_alpha[pixel]==0u;
        const u8 checker=(((x>>3u)^(y>>3u))&1u)?184u:232u;
        display_canvas[offset]=transparent?checker:canvas[offset];
        display_canvas[offset+1u]=transparent?checker:canvas[offset+1u];
        display_canvas[offset+2u]=transparent?checker:canvas[offset+2u];
    }
    console_gui_blit_rgb24_region(canvas_x,canvas_y,display_canvas,CANVAS_WIDTH,CANVAS_HEIGHT,left,top,right-left,bottom-top,canvas_scale);
}

void stamp(i32 center_x, i32 center_y, u32* min_x, u32* min_y,
           u32* max_x, u32* max_y) {
    const i32 radius = (i32)(brush_size / 2u);
    const u32 rgb = tool == 1u ? 0xFFFFFFFFu : palette[selected_color];
    const u8 r = (u8)(rgb >> 16), g = (u8)(rgb >> 8), b = (u8)rgb;

    for (i32 dy = -radius; dy <= radius; ++dy) {
        for (i32 dx = -radius; dx <= radius; ++dx) {
            const i32 px = center_x + dx;
            const i32 py = center_y + dy;
            if (px < 0 || py < 0 || px >= (i32)CANVAS_WIDTH ||
                py >= (i32)CANVAS_HEIGHT) continue;
            if (tool == 9u && dx * dx + dy * dy > radius * radius) continue;
            const u32 index = ((u32)py * CANVAS_WIDTH + (u32)px) * 3u;
            canvas[index]=r; canvas[index+1u]=g; canvas[index+2u]=b;
            canvas_alpha[(u32)py*CANVAS_WIDTH+(u32)px]=(tool==1u&&transparent_background)?0u:255u;
            if ((u32)px < *min_x) *min_x = (u32)px;
            if ((u32)py < *min_y) *min_y = (u32)py;
            if ((u32)px > *max_x) *max_x = (u32)px;
            if ((u32)py > *max_y) *max_y = (u32)py;
        }
    }
}

void restore_canvas_region(u32 left, u32 top, u32 right, u32 bottom) {
    if (right > CANVAS_WIDTH) right = CANVAS_WIDTH;
    if (bottom > CANVAS_HEIGHT) bottom = CANVAS_HEIGHT;
    for (u32 y = top; y < bottom; ++y) {
        for (u32 x = left; x < right; ++x) {
            const u32 offset = (y * CANVAS_WIDTH + x) * 3u;
            canvas[offset]=undo_canvas[offset]; canvas[offset+1u]=undo_canvas[offset+1u]; canvas[offset+2u]=undo_canvas[offset+2u];
            canvas_alpha[y*CANVAS_WIDTH+x]=undo_alpha[y*CANVAS_WIDTH+x];
        }
    }
}

void draw_segment(u32 x0, u32 y0, u32 x1, u32 y1) {
    u32 min_x = CANVAS_WIDTH, min_y = CANVAS_HEIGHT;
    u32 max_x = 0, max_y = 0;
    i32 x = (i32)x0, y = (i32)y0;
    const i32 target_x = (i32)x1, target_y = (i32)y1;
    const i32 dx = target_x > x ? target_x - x : x - target_x;
    const i32 sx = x < target_x ? 1 : -1;
    const i32 dy = target_y > y ? y - target_y : target_y - y;
    const i32 sy = y < target_y ? 1 : -1;
    i32 error = dx + dy;

    for (;;) {
        stamp(x, y, &min_x, &min_y, &max_x, &max_y);
        if (x == target_x && y == target_y) break;
        const i32 twice = error * 2;
        if (twice >= dy) { error += dy; x += sx; }
        if (twice <= dx) { error += dx; y += sy; }
    }

    if (min_x < CANVAS_WIDTH) {
        const u32 pad = 1u;
        min_x = min_x > pad ? min_x - pad : 0u;
        min_y = min_y > pad ? min_y - pad : 0u;
        max_x = max_x + pad < CANVAS_WIDTH ? max_x + pad : CANVAS_WIDTH - 1u;
        max_y = max_y + pad < CANVAS_HEIGHT ? max_y + pad : CANVAS_HEIGHT - 1u;
        blit_dirty(min_x, min_y, max_x + 1u, max_y + 1u);
    }
}
void spray_splat(u32 center_x,u32 center_y) {
    const i32 radius=(i32)(brush_size*3u);
    u32 min_x=CANVAS_WIDTH,min_y=CANVAS_HEIGHT,max_x=0u,max_y=0u;
    for(u32 i=0;i<24u;++i){
        spray_rng=spray_rng*1664525u+1013904223u;
        const i32 dx=(i32)(spray_rng%(u32)(radius*2+1))-radius;
        spray_rng=spray_rng*1664525u+1013904223u;
        const i32 dy=(i32)(spray_rng%(u32)(radius*2+1))-radius;
        if(dx*dx+dy*dy>radius*radius)continue;
        const i32 px=(i32)center_x+dx,py=(i32)center_y+dy;
        if(px<0||py<0||px>=(i32)CANVAS_WIDTH||py>=(i32)CANVAS_HEIGHT)continue;
        u32 left=(u32)px,top=(u32)py,right=left,bottom=top;
        stamp(px,py,&left,&top,&right,&bottom);
        if(left<min_x)min_x=left;if(top<min_y)min_y=top;
        if(right>max_x)max_x=right;if(bottom>max_y)max_y=bottom;
    }
    if(min_x<CANVAS_WIDTH)blit_dirty(min_x,min_y,max_x+1u,max_y+1u);
}

void draw_preview_shape(u32 end_x, u32 end_y) {
    const u32 radius = brush_size / 2u + 1u;
    const u32 new_left_base = stroke_start_x < end_x ? stroke_start_x : end_x;
    const u32 new_top_base = stroke_start_y < end_y ? stroke_start_y : end_y;
    const u32 new_right_base = stroke_start_x > end_x ? stroke_start_x : end_x;
    const u32 new_bottom_base = stroke_start_y > end_y ? stroke_start_y : end_y;
    const u32 new_left = new_left_base > radius ? new_left_base - radius : 0u;
    const u32 new_top = new_top_base > radius ? new_top_base - radius : 0u;
    const u32 new_right = new_right_base + radius + 1u < CANVAS_WIDTH ?
        new_right_base + radius + 1u : CANVAS_WIDTH;
    const u32 new_bottom = new_bottom_base + radius + 1u < CANVAS_HEIGHT ?
        new_bottom_base + radius + 1u : CANVAS_HEIGHT;

    u32 dirty_left = new_left, dirty_top = new_top;
    u32 dirty_right = new_right, dirty_bottom = new_bottom;
    if (preview_valid) {
        if (preview_left < dirty_left) dirty_left = preview_left;
        if (preview_top < dirty_top) dirty_top = preview_top;
        if (preview_right > dirty_right) dirty_right = preview_right;
        if (preview_bottom > dirty_bottom) dirty_bottom = preview_bottom;
    }

    restore_canvas_region(dirty_left, dirty_top, dirty_right, dirty_bottom);
    blit_dirty(dirty_left, dirty_top, dirty_right, dirty_bottom);

    if (tool == 2u) {
        draw_segment(stroke_start_x, stroke_start_y, end_x, end_y);
    } else if (tool == 3u) {
        draw_segment(stroke_start_x, stroke_start_y, end_x, stroke_start_y);
        draw_segment(end_x, stroke_start_y, end_x, end_y);
        draw_segment(end_x, end_y, stroke_start_x, end_y);
        draw_segment(stroke_start_x, end_y, stroke_start_x, stroke_start_y);
    } else if (tool == 7u) {
        const u32 rgb=palette[selected_color];
        const u8 red=(u8)(rgb>>16),green=(u8)(rgb>>8),blue=(u8)rgb;
        for(u32 yy=new_top_base;yy<=new_bottom_base;++yy)
            for(u32 xx=new_left_base;xx<=new_right_base;++xx){
                const u32 offset=(yy*CANVAS_WIDTH+xx)*3u;
                canvas[offset]=red;canvas[offset+1u]=green;canvas[offset+2u]=blue;canvas_alpha[(u32)yy*CANVAS_WIDTH+(u32)xx]=255u;
            }
        blit_dirty(new_left_base,new_top_base,new_right_base+1u,new_bottom_base+1u);
    } else if (tool == 8u) {
        const u32 rgb=palette[selected_color];
        const u8 red=(u8)(rgb>>16),green=(u8)(rgb>>8),blue=(u8)rgb;
        const i32 cx=(i32)(new_left_base+new_right_base)/2;
        const i32 cy=(i32)(new_top_base+new_bottom_base)/2;
        const i32 rx=(i32)(new_right_base-new_left_base)/2;
        const i32 ry=(i32)(new_bottom_base-new_top_base)/2;
        if(rx==0&&ry==0){
            const u32 offset=(new_top_base*CANVAS_WIDTH+new_left_base)*3u;
            canvas[offset]=red;canvas[offset+1u]=green;canvas[offset+2u]=blue;
            canvas_alpha[new_top_base*CANVAS_WIDTH+new_left_base]=255u;
        }else{
            for(i32 yy=(i32)new_top_base;yy<=(i32)new_bottom_base;++yy)
                for(i32 xx=(i32)new_left_base;xx<=(i32)new_right_base;++xx){
                    const i32 nx=rx?((xx-cx)*16384)/rx:0;
                    const i32 ny=ry?((yy-cy)*16384)/ry:0;
                    if(nx*nx+ny*ny>268435456)continue;
                    const u32 offset=((u32)yy*CANVAS_WIDTH+(u32)xx)*3u;
                    canvas[offset]=red;canvas[offset+1u]=green;canvas[offset+2u]=blue;
                    canvas_alpha[(u32)yy*CANVAS_WIDTH+(u32)xx]=255u;
                }
        }
        blit_dirty(new_left_base,new_top_base,new_right_base+1u,new_bottom_base+1u);
    } else if (tool == 5u) {
        static const i32 sine[16] = {
            0,12539,23170,30274,32767,30274,23170,12539,
            0,-12539,-23170,-30274,-32767,-30274,-23170,-12539
        };
        const i32 center_x=(i32)(new_left_base+new_right_base)/2;
        const i32 center_y=(i32)(new_top_base+new_bottom_base)/2;
        const i32 radius_x=(i32)(new_right_base-new_left_base)/2;
        const i32 radius_y=(i32)(new_bottom_base-new_top_base)/2;
        i32 previous_x=center_x+radius_x;
        i32 previous_y=center_y;
        for(u32 i=1u;i<=16u;++i){
            const u32 angle=i&15u;
            const i32 cos_value=sine[(angle+4u)&15u];
            const i32 sin_value=sine[angle];
            const i32 next_x=center_x+(radius_x*cos_value)/32767;
            const i32 next_y=center_y+(radius_y*sin_value)/32767;
            draw_segment((u32)previous_x,(u32)previous_y,(u32)next_x,(u32)next_y);
            previous_x=next_x;previous_y=next_y;
        }
    }

    preview_left = new_left;
    preview_top = new_top;
    preview_right = new_right;
    preview_bottom = new_bottom;
    preview_valid = true;
}

void png_be32(u8* p,u32 v){p[0]=(u8)(v>>24);p[1]=(u8)(v>>16);p[2]=(u8)(v>>8);p[3]=(u8)v;}
u32 png_crc32(const u8* p,u32 n){
    u32 crc=0xFFFFFFFFu;
    for(u32 i=0;i<n;++i){crc^=p[i];for(u32 bit=0;bit<8u;++bit)crc=(crc>>1u)^(0xEDB88320u&(0u-(crc&1u)));}
    return crc^0xFFFFFFFFu;
}
void png_chunk(u32* out,const char type[4],const u8* data,u32 length){
    const u32 start=*out;u32 at=start;png_be32(png_file+at,length);at+=4u;
    for(u32 i=0;i<4u;++i)png_file[at++]=(u8)type[i];
    for(u32 i=0;i<length;++i)png_file[at++]=data[i];
    png_be32(png_file+at,png_crc32(png_file+start+4u,length+4u));*out=at+4u;
}
bool save_png(){
    for(u32 y=0;y<CANVAS_HEIGHT;++y){
        u32 o=y*(CANVAS_WIDTH*4u+1u);png_raw[o++]=0u;
        for(u32 x=0;x<CANVAS_WIDTH;++x){
            const u32 p=y*CANVAS_WIDTH+x,s=p*3u;
            png_raw[o++]=canvas[s];png_raw[o++]=canvas[s+1u];png_raw[o++]=canvas[s+2u];
            png_raw[o++]=transparent_background?canvas_alpha[p]:255u;
        }
    }
    const u8 sig[8]={137u,80u,78u,71u,13u,10u,26u,10u};for(u32 i=0;i<8u;++i)png_file[i]=sig[i];
    u32 out=8u;u8 ihdr[13]={0};ihdr[2]=1u;ihdr[3]=64u;ihdr[7]=180u;ihdr[8]=8u;ihdr[9]=6u;
    png_chunk(&out,"IHDR",ihdr,13u);
    const u32 idat=out;out+=8u;const u32 compressed=out;
    png_file[out++]=0x78u;png_file[out++]=0x01u;
    u32 pos=0u;
    while(pos<PNG_RAW_BYTES){
        u32 n=PNG_RAW_BYTES-pos;if(n>65535u)n=65535u;
        png_file[out++]=(pos+n==PNG_RAW_BYTES)?1u:0u;
        png_file[out++]=(u8)n;png_file[out++]=(u8)(n>>8);
        const u32 inv=(~n)&0xFFFFu;png_file[out++]=(u8)inv;png_file[out++]=(u8)(inv>>8);
        for(u32 i=0;i<n;++i)png_file[out++]=png_raw[pos+i];
        pos+=n;
    }
    u32 adler_a=1u,adler_b=0u;
    for(u32 i=0;i<PNG_RAW_BYTES;++i){adler_a=(adler_a+png_raw[i])%65521u;adler_b=(adler_b+adler_a)%65521u;}
    png_be32(png_file+out,(adler_b<<16u)|adler_a);out+=4u;
    const u32 compressed_length=out-compressed;png_be32(png_file+idat,compressed_length);
    png_file[idat+4u]='I';png_file[idat+5u]='D';png_file[idat+6u]='A';png_file[idat+7u]='T';
    png_be32(png_file+out,png_crc32(png_file+idat+4u,compressed_length+4u));out+=4u;
    png_chunk(&out,"IEND",0,0u);
    if(out>sizeof(png_file))return false;
    return filesystem_write_file("ART.PNG",(const char*)png_file,out);
}

bool inside_canvas(u32 x, u32 y) {
    return x >= canvas_x && y >= canvas_y &&
        x < canvas_x + CANVAS_WIDTH * canvas_scale &&
        y < canvas_y + CANVAS_HEIGHT * canvas_scale;
}
}


void flood_fill(u32 start_x,u32 start_y) {
    const u32 start=(start_y*CANVAS_WIDTH+start_x)*3u;
    const u8 target_r=canvas[start],target_g=canvas[start+1u],target_b=canvas[start+2u];
    const u8 target_alpha=canvas_alpha[start_y*CANVAS_WIDTH+start_x];
    const u32 rgb=palette[selected_color];
    const u8 replacement_r=(u8)(rgb>>16),replacement_g=(u8)(rgb>>8),replacement_b=(u8)rgb;
    if(target_r==replacement_r&&target_g==replacement_g&&target_b==replacement_b){
        set_status("Area already has this color.");
        return;
    }
    u32 head=0,tail=0;
    const u32 first=start_y*CANVAS_WIDTH+start_x;
    canvas[start]=replacement_r;canvas[start+1u]=replacement_g;canvas[start+2u]=replacement_b;canvas_alpha[first]=255u;
    flood_queue[tail++]=first;
    while(head<tail){
        const u32 index=flood_queue[head++];
        const u32 x=index%CANVAS_WIDTH,y=index/CANVAS_WIDTH;
        const u32 neighbors[4]={
            x?index-1u:index,
            x+1u<CANVAS_WIDTH?index+1u:index,
            y?index-CANVAS_WIDTH:index,
            y+1u<CANVAS_HEIGHT?index+CANVAS_WIDTH:index
        };
        for(u32 n=0;n<4u;++n){
            const u32 next=neighbors[n];
            if(next==index)continue;
            const u32 offset=next*3u;
            if(canvas[offset]!=target_r||canvas[offset+1u]!=target_g||canvas[offset+2u]!=target_b||canvas_alpha[next]!=target_alpha)continue;
            canvas[offset]=replacement_r;canvas[offset+1u]=replacement_g;canvas[offset+2u]=replacement_b;canvas_alpha[next]=255u;
            if(tail<CANVAS_PIXELS)flood_queue[tail++]=next;
        }
    }
    set_status("Connected area filled.");
    blit_dirty(0u,0u,CANVAS_WIDTH,CANVAS_HEIGHT);
}


void paint_transform(u32 mode) {
    save_undo_snapshot();
    if (mode == 0u) {
        for (u32 y=0;y<CANVAS_HEIGHT;++y) for (u32 x=0;x<CANVAS_WIDTH/2u;++x) {
            const u32 a=(y*CANVAS_WIDTH+x)*3u;
            const u32 b=(y*CANVAS_WIDTH+(CANVAS_WIDTH-1u-x))*3u;
            for(u32 c=0;c<3u;++c){const u8 t=canvas[a+c];canvas[a+c]=canvas[b+c];canvas[b+c]=t;}
            {const u32 p1=y*CANVAS_WIDTH+x,p2=(mode==0u)?(y*CANVAS_WIDTH+(CANVAS_WIDTH-1u-x)):((CANVAS_HEIGHT-1u-y)*CANVAS_WIDTH+x);const u8 t=canvas_alpha[p1];canvas_alpha[p1]=canvas_alpha[p2];canvas_alpha[p2]=t;}
        }
    } else if (mode == 1u) {
        for (u32 y=0;y<CANVAS_HEIGHT/2u;++y) for (u32 x=0;x<CANVAS_WIDTH;++x) {
            const u32 a=(y*CANVAS_WIDTH+x)*3u;
            const u32 b=((CANVAS_HEIGHT-1u-y)*CANVAS_WIDTH+x)*3u;
            for(u32 c=0;c<3u;++c){const u8 t=canvas[a+c];canvas[a+c]=canvas[b+c];canvas[b+c]=t;}
        }
    } else {
        for(u32 i=0;i<CANVAS_BYTES;++i)canvas[i]=(u8)(255u-canvas[i]);
    }
    preview_valid=false;
    set_status(mode==0u?"Canvas mirrored horizontally.":mode==1u?"Canvas flipped vertically.":"Canvas colors inverted.");
    blit_dirty(0u,0u,CANVAS_WIDTH,CANVAS_HEIGHT);
}

bool paint_app_open() {
    if (!filesystem_ready()) return false;
    fill_canvas(0xFFFFFFFFu);
    undo_available = false;
    redo_available = false;
    active = true;
    drawing = false;
    previous_left = false;
    selected_color = 0;
    brush_size = 4u;
    tool = 0;
    undo_available = false;
    preview_valid = false;
    canvas_x = canvas_y = 0;
    canvas_scale = 1u;
    transparent_background=false;text_cursor_x=text_cursor_y=0u;
    set_status("New canvas. Ctrl+S saves ART.PNG.");
    return true;
}

bool paint_app_import_rgb24(const u8* rgb,u32 width,u32 height) {
    if(!active||!rgb||!width||!height||width>512u||height>512u)return false;
    save_undo_snapshot();
    fill_canvas(0xFFFFFFu);transparent_background=false;
    u32 target_width=CANVAS_WIDTH,target_height=CANVAS_HEIGHT;
    if(width*CANVAS_HEIGHT>height*CANVAS_WIDTH)
        target_height=(height*CANVAS_WIDTH)/width;
    else
        target_width=(width*CANVAS_HEIGHT)/height;
    if(!target_width)target_width=1u;
    if(!target_height)target_height=1u;
    const u32 origin_x=(CANVAS_WIDTH-target_width)/2u;
    const u32 origin_y=(CANVAS_HEIGHT-target_height)/2u;
    for(u32 y=0;y<target_height;++y){
        const u32 source_y=(y*height)/target_height;
        for(u32 x=0;x<target_width;++x){
            const u32 source_x=(x*width)/target_width;
            const u32 source=(source_y*width+source_x)*3u;
            const u32 target=((origin_y+y)*CANVAS_WIDTH+origin_x+x)*3u;
            canvas[target]=rgb[source];canvas[target+1u]=rgb[source+1u];canvas[target+2u]=rgb[source+2u];
            canvas_alpha[(origin_y+y)*CANVAS_WIDTH+origin_x+x]=255u;
        }
    }
    drawing=false;preview_valid=false;
    set_status("PNG imported. Ctrl+S saves ART.PNG; U restores old canvas.");
    blit_dirty(0u,0u,CANVAS_WIDTH,CANVAS_HEIGHT);
    return true;
}

void paint_app_close() {
    active = false;
    drawing = false;
    previous_left = false;
}

void paint_app_draw(u32 x, u32 y, u32 width, u32 height) {
    if (!active || width < 270u || height < 185u) return;

    app_x=x;app_y=y;app_width=width;app_height=height;
    canvas_scale = (width >= CANVAS_WIDTH * 2u + 16u &&
        height >= CANVAS_HEIGHT * 2u + 82u) ? 2u : 1u;
    const u32 display_width = CANVAS_WIDTH * canvas_scale;
    const u32 display_height = CANVAS_HEIGHT * canvas_scale;
    canvas_x = x + (width - display_width) / 2u;
    canvas_y = y + 66u;
    palette_x = x + 5u;
    palette_y = y + 27u;

    console_gui_fill_rect(x, y, width, height, 0x0B1A28u);
    console_gui_fill_rect(x, y, width, 21u, 0x163B58u);
    const char* tool_name = tool == 1u ? "ERASER" :
        tool == 2u ? "LINE" : tool == 3u ? "RECTANGLE" :
        tool == 4u ? "FILL BUCKET" : tool == 5u ? "ELLIPSE" :
        tool == 6u ? "COLOR PICKER" : tool == 7u ? "FILLED RECT" :
        tool == 8u ? "FILLED ELLIPSE" : tool == 9u ? "ROUND BRUSH" : tool == 10u ? "TEXT" : tool == 11u ? "SPRAY" : "BRUSH";
    console_gui_draw_text(x + 5u, y + 5u, tool_name, 0xC5E8FAu);
    console_gui_draw_text(x + 105u, y + 5u,
        "M Text A Alpha  Ctrl+S PNG  B Brush Q Round P Spray E Erase L Line R Rect F Fill O Oval", 0xA9C7D9u);

    for (u32 i = 0; i < PALETTE_COUNT; ++i) {
        const u32 row = i / 8u;
        const u32 column = i % 8u;
        const u32 swatch_x = x + 5u + column * 27u;
        const u32 swatch_y = y + 27u + row * 18u;
        console_gui_fill_rect(swatch_x, swatch_y, 22u, 15u, palette[i]);
        if (i == selected_color) {
            console_gui_fill_rect(swatch_x - 2u, swatch_y - 2u, 26u, 2u, 0x58D8FFu);
            console_gui_fill_rect(swatch_x - 2u, swatch_y + 15u, 26u, 2u, 0x58D8FFu);
        }
    }

    console_gui_fill_rect(canvas_x - 3u, canvas_y - 3u,
        display_width + 6u, display_height + 6u, 0xC4D3DEu);
    blit_dirty(0u,0u,CANVAS_WIDTH,CANVAS_HEIGHT);

    const u32 footer_y = y + height - 19u;
    console_gui_fill_rect(x, footer_y, width, 19u, 0x132E45u);
    console_gui_draw_text(x + 5u, footer_y + 4u, status, 0x9FE0B7u);
}

bool paint_app_key(int key, u32 x, u32 y, u32 width, u32 height) {
    if (!active) return false;
    bool handled = true;
    if(tool==10u&&key==9){
        tool=0u;
        set_status("Text complete. S saves PNG; choose M to type again.");
        console_write_line("KIXPAINT_TEXT_EXIT_PASS");
        paint_app_draw(x,y,width,height);
        return true;
    }
    if(tool==10u&&key>=32&&key<=126){
        save_undo_snapshot();const u32 glyph=(u32)(u8)key,rgb=palette[selected_color];
        for(u32 row=0;row<8u;++row)for(u32 col=0;col<8u;++col){
            if(!(kix_font8x8[glyph][row]&(1u<<col)))continue;
            const u32 px=text_cursor_x+col,py=text_cursor_y+row;if(px>=CANVAS_WIDTH||py>=CANVAS_HEIGHT)continue;
            const u32 offset=(py*CANVAS_WIDTH+px)*3u;
            canvas[offset]=(u8)(rgb>>16);canvas[offset+1u]=(u8)(rgb>>8);canvas[offset+2u]=(u8)rgb;canvas_alpha[py*CANVAS_WIDTH+px]=255u;
        }
        text_cursor_x+=8u;if(text_cursor_x+8u>=CANVAS_WIDTH){text_cursor_x=0u;text_cursor_y+=10u;}
        if(text_cursor_y+8u>=CANVAS_HEIGHT)text_cursor_y=0u;
        set_status("Text added. Press Tab or click a palette color to finish.");
        console_write_line("KIXPAINT_TEXT_INPUT_PASS");blit_dirty(0u,0u,CANVAS_WIDTH,CANVAS_HEIGHT);paint_app_draw(x,y,width,height);return true;
    }
    if(tool==10u&&(key==10||key==13)){text_cursor_x=0u;text_cursor_y+=10u;if(text_cursor_y+8u>=CANVAS_HEIGHT)text_cursor_y=0u;return true;}
    if (key == 19 || key == 's' || key == 'S') {
        const bool saved=save_png();
        set_status(saved ? "Saved ART.PNG (RGBA) to FAT32." : "PNG save failed: check FAT32 space.");
        if(saved)console_write_line("KIXPAINT_PNG_SAVE_PASS");
    } else if(key=='a'||key=='A'){
        save_undo_snapshot();transparent_background=!transparent_background;
        for(u32 i=0;i<CANVAS_PIXELS;++i){
            if(!transparent_background)canvas_alpha[i]=255u;
            else if(canvas[i*3u]==255u&&canvas[i*3u+1u]==255u&&canvas[i*3u+2u]==255u)canvas_alpha[i]=0u;
        }
        set_status(transparent_background?"Transparent checkerboard enabled; PNG keeps alpha.":"Opaque white background restored.");
        if(transparent_background)console_write_line("KIXPAINT_ALPHA_PASS");
    } else if(key=='m'||key=='M'){
        tool=10u;text_cursor_x=8u;text_cursor_y=8u;set_status("Text tool: click canvas, then type. Pick a palette color to exit.");
        console_write_line("KIXPAINT_TEXT_TOOL_PASS");
    } else if (key == 'b' || key == 'B') {
        tool = 0u;
        set_status("Brush selected.");
    } else if (key == 'q' || key == 'Q') {
        tool = 9u;
        set_status("Round brush selected.");
    } else if (key == 'p' || key == 'P') {
        tool = 11u;
        set_status("Spray selected; hold the mouse button to paint.");
    } else if (key == 'h' || key == 'H') {
        paint_transform(0u);
    } else if (key == 'v' || key == 'V') {
        paint_transform(1u);
    } else if (key == 'n' || key == 'N') {
        paint_transform(2u);
    } else if (key == 'e' || key == 'E') {
        tool = 1u;
        set_status("Eraser selected.");
    } else if (key == 'l' || key == 'L') {
        tool = 2u;
        set_status("Straight line tool selected.");
    } else if (key == 'r' || key == 'R') {
        tool = 3u;
        set_status("Rectangle tool selected.");
    } else if (key == 'f' || key == 'F') {
        tool = 4u;
        set_status("Fill bucket selected.");
    } else if (key == 'o' || key == 'O') {
        tool = 5u;
        set_status("Ellipse tool selected.");
    } else if (key == 'i' || key == 'I') {
        tool = 6u;
        set_status("Color picker: tap a color on the canvas.");
    } else if (key == 't' || key == 'T') {
        tool = 7u;
        set_status("Filled rectangle selected.");
    } else if (key == 'g' || key == 'G') {
        tool = 8u;
        set_status("Filled ellipse selected.");
    } else if (key == '[' || key == '-') {
        if (brush_size > 1u) --brush_size;
        set_status("Brush size decreased.");
    } else if (key == ']' || key == '=') {
        if (brush_size < 18u) ++brush_size;
        set_status("Brush size increased.");
    } else if (key == 'u' || key == 'U' || key == 26) {
        if (undo_available) {
            copy_canvas(redo_canvas, canvas);copy_alpha(redo_alpha,canvas_alpha);
            copy_canvas(canvas, undo_canvas);copy_alpha(canvas_alpha,undo_alpha);
            undo_available = false;
            redo_available = true;
            set_status("Undo complete. Ctrl+Y can redo.");
        } else {
            set_status("Nothing to undo.");
        }
    } else if (key == 'y' || key == 'Y' || key == 25) {
        if (redo_available) {
            copy_canvas(undo_canvas, canvas);copy_alpha(undo_alpha,canvas_alpha);
            copy_canvas(canvas, redo_canvas);copy_alpha(canvas_alpha,redo_alpha);
            undo_available = true;
            redo_available = false;
            set_status("Redo complete.");
        } else {
            set_status("Nothing to redo.");
        }
    } else if (key == 'c' || key == 'C') {
        save_undo_snapshot();
        fill_canvas(0xFFFFFFFFu);
        preview_valid = false;
        set_status("Canvas cleared.");
    } else if (key >= '1' && key <= '9') {
        selected_color = (u32)(key - '1');
        tool = 0u;
        set_status("Palette color selected.");
    } else {
        handled = false;
    }

    if (handled) paint_app_draw(x, y, width, height);
    return handled;
}

bool paint_app_mouse(u32 mouse_x, u32 mouse_y, u8 buttons) {
    if (!active) return false;
    const bool left = (buttons & 1u) != 0;
    const bool just_pressed = left && !previous_left;
    bool handled = false;

    if (just_pressed) {
        if (mouse_y >= palette_y - 2u && mouse_y < palette_y + 35u &&
            mouse_x >= palette_x - 2u) {
            const u32 relative_x = mouse_x - palette_x;
            const u32 relative_y = mouse_y - palette_y;
            const u32 column = relative_x / 27u;
            const u32 row = relative_y / 18u;
            const u32 index = row * 8u + column;
            if (row < 2u && column < 8u && relative_x % 27u < 24u &&
                relative_y % 18u < 17u && index < PALETTE_COUNT) {
                selected_color = index;
                tool = 0u;
                set_status("Palette color selected.");
                handled = true;
            }
        } else if (inside_canvas(mouse_x, mouse_y)) {
            const u32 px = (mouse_x - canvas_x) / canvas_scale;
            const u32 py = (mouse_y - canvas_y) / canvas_scale;
            last_x = px;
            last_y = py;
            stroke_start_x = px;
            stroke_start_y = py;
            preview_valid = false;
            if(tool==10u){text_cursor_x=px;text_cursor_y=py;set_status("Text cursor placed. Type; palette click exits Text mode.");}
            else if(tool==6u){
                const u32 offset=(py*CANVAS_WIDTH+px)*3u;
                const i32 cr=canvas[offset],cg=canvas[offset+1u],cb=canvas[offset+2u];
                u32 best=0;u32 best_distance=0xFFFFFFFFu;
                for(u32 i=0;i<PALETTE_COUNT;++i){
                    const i32 dr=cr-(i32)((palette[i]>>16)&255u);
                    const i32 dg=cg-(i32)((palette[i]>>8)&255u);
                    const i32 db=cb-(i32)(palette[i]&255u);
                    const u32 distance=(u32)(dr*dr+dg*dg+db*db);
                    if(distance<best_distance){best_distance=distance;best=i;}
                }
                selected_color=best;tool=0u;
                set_status("Color sampled from canvas.");
                if(app_width&&app_height)paint_app_draw(app_x,app_y,app_width,app_height);
            }else{
                save_undo_snapshot();
                if(tool==4u){
                    flood_fill(px,py);
                    if(app_width&&app_height)paint_app_draw(app_x,app_y,app_width,app_height);
                }else{
                    drawing = true;
                    if(tool==11u)spray_splat(px,py);
                    else if (tool == 2u || tool == 3u || tool == 5u || tool == 7u || tool == 8u) draw_preview_shape(px, py);
                    else draw_segment(px, py, px, py);
                }
            }
            handled = true;
        }
    } else if (left && drawing && inside_canvas(mouse_x, mouse_y)) {
        const u32 px = (mouse_x - canvas_x) / canvas_scale;
        const u32 py = (mouse_y - canvas_y) / canvas_scale;
        if(tool==11u)spray_splat(px,py);
        else if (tool == 2u || tool == 3u || tool == 5u || tool == 7u || tool == 8u) draw_preview_shape(px, py);
        else draw_segment(last_x, last_y, px, py);
        last_x = px;
        last_y = py;
        handled = true;
    }

    if (!left && previous_left) {
        drawing = false;
        preview_valid = false;
    }
    previous_left = left;
    if (handled && just_pressed && !drawing) {
        // The palette is small; redraw its active marker without touching the canvas.
        console_gui_fill_rect(palette_x - 2u, palette_y - 2u, 8u * 27u, 37u, 0x0B1A28u);
        for (u32 i = 0; i < PALETTE_COUNT; ++i) {
            const u32 sx = palette_x + (i % 8u) * 27u;
            const u32 sy = palette_y + (i / 8u) * 18u;
            console_gui_fill_rect(sx, sy, 22u, 15u, palette[i]);
            if (i == selected_color) {
                console_gui_fill_rect(sx - 2u, sy - 2u, 26u, 2u, 0x58D8FFu);
                console_gui_fill_rect(sx - 2u, sy + 15u, 26u, 2u, 0x58D8FFu);
            }
        }
    }
    return handled;
}
