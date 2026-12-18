#include "tinycc_runtime.h"
#include "kix_program.h"
#include "kix_ui.h"
#include <stddef.h>
#include <stdarg.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <ctype.h>
#include <errno.h>
#include <assert.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <time.h>
#include <sys/mman.h>
#include <time.h>

#define APP_W 320u
#define APP_H 240u
#define SOURCE_CAP 8192u
static unsigned char app_frame[APP_W*APP_H*3u];
static char source_name[13];
static char source_text[SOURCE_CAP];
static char compile_text[SOURCE_CAP+32u];

static void report_tcc_error(void *opaque,const char *message){
    (void)opaque;
    kix_tcc_output_text(message?message:"TinyCC error");
    if(!message||!strchr(message,'\n'))kix_tcc_output_line("");
}

static void add_symbol(TCCState *s,const char *name,const void *address){
    (void)tcc_add_symbol(s,name,address);
}
#define KIX_TCC_SYMBOL(s,fn) add_symbol((s),#fn,(const void *)(uintptr_t)&fn)

static void register_runtime(TCCState *s){
    KIX_TCC_SYMBOL(s,printf);
    KIX_TCC_SYMBOL(s,vprintf);
    KIX_TCC_SYMBOL(s,fprintf);
    KIX_TCC_SYMBOL(s,vfprintf);
    KIX_TCC_SYMBOL(s,snprintf);
    KIX_TCC_SYMBOL(s,sprintf);
    KIX_TCC_SYMBOL(s,vsnprintf);
    KIX_TCC_SYMBOL(s,puts);
    KIX_TCC_SYMBOL(s,putchar);
    KIX_TCC_SYMBOL(s,getchar);
    KIX_TCC_SYMBOL(s,fgetc);
    KIX_TCC_SYMBOL(s,fputs);
    KIX_TCC_SYMBOL(s,fwrite);
    KIX_TCC_SYMBOL(s,fread);
    KIX_TCC_SYMBOL(s,fflush);
    KIX_TCC_SYMBOL(s,fopen);
    KIX_TCC_SYMBOL(s,fclose);
    KIX_TCC_SYMBOL(s,fseek);
    KIX_TCC_SYMBOL(s,ftell);
    KIX_TCC_SYMBOL(s,feof);
    KIX_TCC_SYMBOL(s,ferror);
    KIX_TCC_SYMBOL(s,fileno);
    KIX_TCC_SYMBOL(s,fgets);
    KIX_TCC_SYMBOL(s,perror);
    KIX_TCC_SYMBOL(s,realpath);
    KIX_TCC_SYMBOL(s,strerror);
    KIX_TCC_SYMBOL(s,strtof);
    KIX_TCC_SYMBOL(s,strtold);
    KIX_TCC_SYMBOL(s,strtoll);
    KIX_TCC_SYMBOL(s,strtoull);
    KIX_TCC_SYMBOL(s,time);
    KIX_TCC_SYMBOL(s,gettimeofday);
    KIX_TCC_SYMBOL(s,time);
    KIX_TCC_SYMBOL(s,localtime);
    KIX_TCC_SYMBOL(s,gmtime);
    KIX_TCC_SYMBOL(s,ctime);
    KIX_TCC_SYMBOL(s,difftime);
    KIX_TCC_SYMBOL(s,getenv);
    KIX_TCC_SYMBOL(s,open);
    KIX_TCC_SYMBOL(s,close);
    KIX_TCC_SYMBOL(s,read);
    KIX_TCC_SYMBOL(s,write);
    KIX_TCC_SYMBOL(s,lseek);
    KIX_TCC_SYMBOL(s,access);
    KIX_TCC_SYMBOL(s,stat);
    KIX_TCC_SYMBOL(s,fstat);
    KIX_TCC_SYMBOL(s,unlink);
    KIX_TCC_SYMBOL(s,getcwd);
    KIX_TCC_SYMBOL(s,chdir);
    KIX_TCC_SYMBOL(s,getpid);
    KIX_TCC_SYMBOL(s,mprotect);
    KIX_TCC_SYMBOL(s,stdin);
    KIX_TCC_SYMBOL(s,stdout);
    KIX_TCC_SYMBOL(s,stderr);
    KIX_TCC_SYMBOL(s,malloc);
    KIX_TCC_SYMBOL(s,calloc);
    KIX_TCC_SYMBOL(s,realloc);
    KIX_TCC_SYMBOL(s,free);
    KIX_TCC_SYMBOL(s,memcpy);
    KIX_TCC_SYMBOL(s,memmove);
    KIX_TCC_SYMBOL(s,memset);
    KIX_TCC_SYMBOL(s,memchr);
    KIX_TCC_SYMBOL(s,memcmp);
    KIX_TCC_SYMBOL(s,strlen);
    KIX_TCC_SYMBOL(s,strcmp);
    KIX_TCC_SYMBOL(s,strncmp);
    KIX_TCC_SYMBOL(s,strcpy);
    KIX_TCC_SYMBOL(s,strncpy);
    KIX_TCC_SYMBOL(s,strcat);
    KIX_TCC_SYMBOL(s,strchr);
    KIX_TCC_SYMBOL(s,strrchr);
    KIX_TCC_SYMBOL(s,strstr);
    KIX_TCC_SYMBOL(s,strdup);
    KIX_TCC_SYMBOL(s,strpbrk);
    KIX_TCC_SYMBOL(s,strspn);
    KIX_TCC_SYMBOL(s,strcspn);
    KIX_TCC_SYMBOL(s,strtok);
    KIX_TCC_SYMBOL(s,strcasecmp);
    KIX_TCC_SYMBOL(s,strncasecmp);
    KIX_TCC_SYMBOL(s,atoi);
    KIX_TCC_SYMBOL(s,strtol);
    KIX_TCC_SYMBOL(s,strtoul);
    KIX_TCC_SYMBOL(s,strtod);
    KIX_TCC_SYMBOL(s,exit);
    KIX_TCC_SYMBOL(s,longjmp);
    KIX_TCC_SYMBOL(s,kix_setjmp);
    KIX_TCC_SYMBOL(s,abort);
    KIX_TCC_SYMBOL(s,__kix_assert_fail);
    KIX_TCC_SYMBOL(s,abs);
    KIX_TCC_SYMBOL(s,labs);
    KIX_TCC_SYMBOL(s,qsort);
    KIX_TCC_SYMBOL(s,rand);
    KIX_TCC_SYMBOL(s,srand);
    KIX_TCC_SYMBOL(s,isalpha);
    KIX_TCC_SYMBOL(s,isalnum);
    KIX_TCC_SYMBOL(s,isdigit);
    KIX_TCC_SYMBOL(s,isspace);
    KIX_TCC_SYMBOL(s,isupper);
    KIX_TCC_SYMBOL(s,islower);
    KIX_TCC_SYMBOL(s,isprint);
    KIX_TCC_SYMBOL(s,isgraph);
    KIX_TCC_SYMBOL(s,ispunct);
    KIX_TCC_SYMBOL(s,iscntrl);
    KIX_TCC_SYMBOL(s,isxdigit);
    KIX_TCC_SYMBOL(s,toupper);
    KIX_TCC_SYMBOL(s,tolower);
    KIX_TCC_SYMBOL(s,fabs);
    KIX_TCC_SYMBOL(s,floor);
    KIX_TCC_SYMBOL(s,ceil);
    KIX_TCC_SYMBOL(s,sqrt);
    KIX_TCC_SYMBOL(s,pow);
    KIX_TCC_SYMBOL(s,fmod);
    KIX_TCC_SYMBOL(s,frexp);
    KIX_TCC_SYMBOL(s,ldexp);
    KIX_TCC_SYMBOL(s,ldexpl);
    KIX_TCC_SYMBOL(s,modf);
    (void)tcc_add_symbol(s,"errno",(const void *)(uintptr_t)&errno);
}

static void draw_result(const char *title,const char *message){
    kixui_rect(app_frame,APP_W,APP_H,0,0,(int)APP_W,(int)APP_H,7,10,20);
    kixui_rect(app_frame,APP_W,APP_H,0,0,(int)APP_W,22,13,49,74);
    kixui_text(app_frame,APP_W,APP_H,8,7,title,157,226,255);
    unsigned int total=0;
    for(const char *p=message;*p;++p)if(*p=='\n')++total;
    unsigned int skip=total>18u?total-18u:0u;
    unsigned int line=0,y=30;
    char text[65];unsigned int n=0;
    for(const char *p=message;*p&&y<210;p++){
        if(*p=='\n'){
            if(line>=skip){text[n]=0;kixui_text(app_frame,APP_W,APP_H,7,(int)y,text,220,232,242);y+=10u;}
            ++line;n=0;continue;
        }
        if(n+1u<sizeof(text))text[n++]=*p;
        else{
            if(line>=skip){text[n]=0;kixui_text(app_frame,APP_W,APP_H,7,(int)y,text,220,232,242);y+=10u;}
            ++line;n=0;text[n++]=*p;
        }
    }
    if(n&&y<210u&&line>=skip){text[n]=0;kixui_text(app_frame,APP_W,APP_H,7,(int)y,text,220,232,242);}
    kixui_rect(app_frame,APP_W,APP_H,0,216,(int)APP_W,24,9,21,34);
    kixui_text(app_frame,APP_W,APP_H,8,222,"TINYCC I386 / RING 3",140,211,235);
    kixui_text(app_frame,APP_W,APP_H,8,232,"ESC CLOSE",140,211,235);
}

static int read_source(const KixProgramAPI *api){
    unsigned char path[16];unsigned int n=0;
    if(api->file_read("CCINPUT.TXT",path,sizeof(path)-1u,&n)!=0||!n||n>=sizeof(source_name)){
        kix_tcc_output_line("TinyCC: CCINPUT.TXT is missing or invalid.");return 0;
    }
    memcpy(source_name,path,n);source_name[n]=0;
    n=0;
    if(api->file_read(source_name,(unsigned char*)source_text,sizeof(source_text)-1u,&n)!=0){
        kix_tcc_output_line("TinyCC: could not read the selected C source.");return 0;
    }
    if(n>=sizeof(source_text)-1u){
        kix_tcc_output_line("TinyCC: source file exceeds the 8 KiB Nano limit.");return 0;
    }
    source_text[n]=0;
    return 1;
}

void _start(const KixProgramAPI *api){
    if(!api||!api->alloc||!api->file_read||!api->gui_open||!api->gui_blit||
       !api->gui_poll_key||!api->sleep)return;
    api->puts("KIX_TCC_INIT_BEGIN\n");
    kix_tcc_runtime_init(api);
    api->puts("KIX_TCC_INIT_PASS\n");
    api->puts("KIX_TINYCC_RING3_READY\n");
    kix_tcc_output_line("Tiny C Compiler (TinyCC) - i386");
    kix_tcc_output_line("Copyright upstream TinyCC contributors; LGPL 2.1+");
    api->puts("KIX_TCC_SOURCE_BEGIN\n");
    if(!read_source(api)){
        unsigned int win=api->gui_open("TinyCC - Error");
        if(win){draw_result("TINYCC ERROR",kix_tcc_output());api->gui_blit(win,app_frame,APP_W,APP_H);
            for(;;){int key=api->gui_poll_key(win);if(key==27||key==17)break;api->sleep(1u);}
            api->gui_close(win);}
        return;
    }
    api->puts("KIX_TCC_SOURCE_PASS\n");

    tcc_set_realloc(kix_tcc_realloc);
    api->puts("KIX_TCC_ALLOCATOR_PASS\n");
    api->puts("KIX_TCC_NEW_BEGIN\n");
    TCCState *state=tcc_new();
    api->puts("KIX_TCC_NEW_RETURNED\n");
    int compile_ok=0,run_result=-1;
    if(!state){
        kix_tcc_output_line("TinyCC: could not allocate compiler state.");
    }else{
        api->puts("KIX_TCC_STATE_VALID\n");
        tcc_set_error_func(state,0,report_tcc_error);
        api->puts("KIX_TCC_ERROR_FUNC_PASS\n");
        (void)tcc_add_sysinclude_path(state,"/");
        api->puts("KIX_TCC_SYSINCLUDE_PASS\n");
        (void)tcc_add_include_path(state,"/");
        api->puts("KIX_TCC_INCLUDE_PASS\n");
        (void)tcc_set_options(state,"-nostdlib -std=gnu11");
        api->puts("KIX_TCC_OPTIONS_PASS\n");
        static const char kix_define[]="#define __KIX_OS__ 1\n";
        unsigned int define_length=(unsigned int)sizeof(kix_define)-1u;
        unsigned int source_length=(unsigned int)strlen(source_text);
        memcpy(compile_text,kix_define,define_length);
        memcpy(compile_text+define_length,source_text,source_length+1u);
        api->puts("KIX_TCC_DEFINE_PASS\n");
        if(tcc_set_output_type(state,TCC_OUTPUT_MEMORY)!=0){
            kix_tcc_output_line("TinyCC: could not initialize memory output.");
        }else{
            register_runtime(state);
            api->puts("KIX_TCC_SYMBOLS_PASS\n");
            kix_tcc_output_line("Compiling source...");
            if(tcc_compile_string(state,compile_text)==0){
                compile_ok=1;
                api->puts("KIX_TINYCC_COMPILE_PASS\n");
                if(tcc_add_file(state,"libtcc1.a")!=0){
                    kix_tcc_output_line("TinyCC: could not load libtcc1.a; rebuild the system image.");
                }else if(tcc_relocate(state)==0){
                    void *entry=tcc_get_symbol(state,"main");
                    if(entry){
                        kix_tcc_output_line("Running main() in Ring 3...");
                        kix_tcc_user_start();
                        g_user_exit_active=1;
                        if(setjmp(g_user_exit_env)==0)
                            run_result=((int(*)(int,char**))(uintptr_t)entry)(0,0);
                        else
                            run_result=g_user_exit_code;
                        g_user_exit_active=0;
                        if(kix_tcc_user_stop())api->puts("KIX_TINYCC_OUTPUT_CAPTURED\\n");
                        char result_text[48];
                        snprintf(result_text,sizeof(result_text),"Program finished. Return code: %d",run_result);
                        kix_tcc_output_line(result_text);
                        api->puts("KIX_TINYCC_RUN_PASS\n");
                        if(kix_tcc_output()[0])api->puts("KIX_TINYCC_OUTPUT_CAPTURED\n");
                    }else{
                        kix_tcc_output_line("TinyCC: no main() function was found.");
                    }
                }else{
                    kix_tcc_output_line("TinyCC: relocation failed (memory or unresolved symbol).");
                }
            }else{
                kix_tcc_output_line("TinyCC: compilation failed.");
            }
        }
        tcc_delete(state);
    }
    (void)compile_ok;
    unsigned int win=api->gui_open("TinyCC - Output");
    if(!win)return;
    draw_result("TINYCC / OUTPUT",kix_tcc_output());
    (void)api->gui_blit(win,app_frame,APP_W,APP_H);
    for(;;){
        int key=api->gui_poll_key(win);
        if(key==27||key==17)break;
        api->sleep(1u);
    }
    (void)api->gui_close(win);
    api->puts("KIX_TINYCC_DONE\n");
}
