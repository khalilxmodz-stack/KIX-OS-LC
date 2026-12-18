#include "html_viewer.hpp"
#include "filesystem.hpp"
#include "console.hpp"

namespace {
char html_data[4096];
char html_name[48];
bool html_loaded=false;

bool equal_ci(const char* a,const char* b){
 while(*a&&*b){char x=*a++,y=*b++;if(x>='A'&&x<='Z')x=(char)(x-'A'+'a');if(y>='A'&&y<='Z')y=(char)(y-'A'+'a');if(x!=y)return false;}return *a==0&&*b==0;
}
void copy_text(char* out,u32 cap,const char* in){u32 i=0;if(!cap)return;while(in&&in[i]&&i+1u<cap){out[i]=in[i];++i;}out[i]=0;}
bool starts_with_ci(const char* p,const char* token){while(*token){char a=*p++,b=*token++;if(a>='A'&&a<='Z')a=(char)(a-'A'+'a');if(b>='A'&&b<='Z')b=(char)(b-'A'+'a');if(a!=b)return false;}return true;}
struct HtmlRenderer {
 const char* source;
 u32 x,y,width,height,scroll,line,shown,columns,max_lines;
 char text[128];
 u32 length;
 u32 style;
 bool render,ignore;
};
void emit_line(HtmlRenderer& r){
 if(r.length||r.line==0u){
  if(r.render&&r.line>=r.scroll&&r.shown<r.max_lines){
   const u32 color=r.style==1u?0x69D9FFu:(r.style==2u?0xA7D9FFu:(r.style==3u?0x8BE0A8u:0xE2EDF7u));
   console_gui_draw_text(r.x,r.y+r.shown*16u,r.text,color);++r.shown;
  }
  ++r.line;
 }
 r.length=0;r.text[0]=0;
}
void append_char(HtmlRenderer& r,char c){
 if(c=='\r')return;
 if(c=='\n'||c=='\t')c=' ';
 if(c==' '&&(!r.length||r.text[r.length-1u]==' '))return;
 if(r.length>=r.columns||r.length+1u>=sizeof(r.text)){emit_line(r);}
 if(c==' '&&!r.length)return;
 r.text[r.length++]=c;r.text[r.length]=0;
}
void parse_tag(HtmlRenderer& r,const char* tag,bool closing){
 if(equal_ci(tag,"script")||equal_ci(tag,"style")||equal_ci(tag,"title")){r.ignore=!closing;return;}
 if(r.ignore)return;
 if(equal_ci(tag,"h1")){if(closing){emit_line(r);r.style=0u;}else{if(r.length)emit_line(r);r.style=1u;}}
 else if(equal_ci(tag,"h2")||equal_ci(tag,"h3")){if(closing){emit_line(r);r.style=0u;}else{if(r.length)emit_line(r);r.style=2u;}}
 else if(equal_ci(tag,"p")||equal_ci(tag,"div")||equal_ci(tag,"section")||equal_ci(tag,"article")||equal_ci(tag,"header")||equal_ci(tag,"footer")){
  if(closing){emit_line(r);r.style=0u;}else if(r.length)emit_line(r);
 }
 else if(equal_ci(tag,"li")){if(closing)emit_line(r);else{if(r.length)emit_line(r);r.style=3u;append_char(r,'-');append_char(r,' ');}}
 else if(equal_ci(tag,"br")||equal_ci(tag,"hr")){if(equal_ci(tag,"hr")){if(r.length)emit_line(r);for(u32 i=0;i<r.columns&&i<90u;++i)append_char(r,'-');}emit_line(r);}
 else if(equal_ci(tag,"title")){r.ignore=!closing;}
 else if(equal_ci(tag,"body")){if(closing)emit_line(r);}
}
void parse_document(HtmlRenderer& r){
 const char* p=r.source;
 const u32 stop=r.max_lines==0xFFFFFFFFu?0xFFFFFFFFu:r.scroll+r.max_lines+2u;
 while(*p&&r.line<stop){
  if(*p=='<'){
   ++p;bool closing=false;if(*p=='/'){closing=true;++p;}
   char tag[24];u32 n=0;
   while(*p&&*p!='>'&&*p!=' '&&*p!='/'&&n+1u<sizeof(tag))tag[n++]=*p++;
   tag[n]=0;
   while(*p&&*p!='>')++p;if(*p=='>')++p;
   if(n)parse_tag(r,tag,closing);
   continue;
  }
  if(!r.ignore&&*p=='&'){
   if(starts_with_ci(p,"&amp;")){append_char(r,'&');p+=5;continue;}
   if(starts_with_ci(p,"&lt;")){append_char(r,'<');p+=4;continue;}
   if(starts_with_ci(p,"&gt;")){append_char(r,'>');p+=4;continue;}
   if(starts_with_ci(p,"&quot;")){append_char(r,'"');p+=6;continue;}
   if(starts_with_ci(p,"&nbsp;")){append_char(r,' ');p+=6;continue;}
  }
  if(!r.ignore)append_char(r,*p);
  ++p;
 }
 if(r.length)emit_line(r);
}
}
bool html_viewer_open(const char* path){
 if(!filesystem_ready())return false;
 if(!path||!*path){
  copy_text(html_data,sizeof(html_data),"<h1>KIX HTML Viewer</h1><p>Create a page with touch PAGE.HTML, edit it using nano PAGE.HTML, then open it with html PAGE.HTML.</p><p>This lightweight viewer supports basic headings, paragraphs, lists and line breaks. Scripts and CSS are not executed.</p>");
  copy_text(html_name,sizeof(html_name),"NEW.HTML");html_loaded=true;return true;
 }
 u32 bytes=0;if(!filesystem_read_file(path,html_data,sizeof(html_data)-1u,&bytes))return false;
 if(bytes>=sizeof(html_data))return false;
 html_data[bytes]=0;copy_text(html_name,sizeof(html_name),path);html_loaded=true;return true;
}
void html_viewer_close(){html_loaded=false;html_data[0]=0;html_name[0]=0;}
bool html_viewer_is_open(){return html_loaded;}
const char* html_viewer_filename(){return html_name;}
void html_viewer_draw(u32 x,u32 y,u32 width,u32 height,u32 scroll){
 if(!html_loaded){console_gui_draw_text(x,y,"No HTML document is loaded.",0xFFB18Eu);return;}
 console_gui_fill_rect(x,y,width,height,0x071321u);
 console_gui_draw_text(x,y,"LOCAL HTML VIEW  |  BASIC TAGS  |  NO JAVASCRIPT",0x77D4FFu);
 HtmlRenderer r={html_data,x,y+22u,width,height,scroll,0u,0u,0u,0u,{},0u,0u,true,false};
 r.columns=width/8u;if(r.columns>120u)r.columns=120u;if(!r.columns)r.columns=1u;
 r.max_lines=height>28u?(height-28u)/16u:1u;
 parse_document(r);
 if(r.line>scroll+r.max_lines)console_gui_draw_text(x,y+height-14u,"Scroll: Up / Down / Page Up / Page Down",0x8CB8D4u);
}
u32 html_viewer_line_count(u32 width){
 if(!html_loaded)return 0u;
 HtmlRenderer r={html_data,0u,0u,width,0u,0u,0u,0u,0u,0u,{},0u,0u,false,false};
 r.columns=width/8u;if(r.columns>120u)r.columns=120u;if(!r.columns)r.columns=1u;
 r.max_lines=0xFFFFFFFFu;parse_document(r);return r.line;
}
