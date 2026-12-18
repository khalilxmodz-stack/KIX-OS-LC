#include "tinycc_runtime.h"
#include "kix_program.h"
#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>
#include <ctype.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <sys/mman.h>

#define TCC_ARENA_BYTES 0x000F0000u
#define TCC_ARENA_COUNT 4u
#define TCC_OUTPUT_CAP 8192u
#define TCC_FILE_CAP 131072u
#define TCC_FD_FIRST 3
#define TCC_FD_COUNT 12

typedef struct HeapBlock {
    unsigned int size;
    unsigned int free;
    struct HeapBlock *next;
    unsigned int reserved;
} HeapBlock;

typedef struct KixFileDesc {
    unsigned int used;
    unsigned int size;
    unsigned int position;
    unsigned char *data;
} KixFileDesc;

struct KixFILE { int fd; int standard; };
static struct KixFILE kix_stdin_file={0,1}, kix_stdout_file={1,1}, kix_stderr_file={2,1};
FILE *stdin=(FILE *)&kix_stdin_file;
FILE *stdout=(FILE *)&kix_stdout_file;
FILE *stderr=(FILE *)&kix_stderr_file;

static const KixProgramAPI *g_api;
static unsigned char *g_arenas[TCC_ARENA_COUNT];
static HeapBlock *g_first_blocks[TCC_ARENA_COUNT];
static KixFileDesc g_fds[TCC_FD_COUNT];
static char g_output[TCC_OUTPUT_CAP];
static unsigned int g_output_length;
int g_user_code_active;
int g_user_output_seen;
jmp_buf g_user_exit_env;
int g_user_exit_active;
int g_user_exit_code;
static unsigned int g_rand_seed=0x4B495831u;
int errno;
char **environ=0;

static unsigned int align8(unsigned int n){return(n+7u)&~7u;}
static void out_char(char c){
    if(g_user_code_active)g_user_output_seen=1;
    if(g_output_length+1u<TCC_OUTPUT_CAP){
        g_output[g_output_length++]=c;
        g_output[g_output_length]=0;
    }
}
void kix_tcc_output_clear(void){g_output_length=0;g_output[0]=0;}
void kix_tcc_user_start(void){g_user_code_active=1;g_user_output_seen=0;}
int kix_tcc_user_stop(void){g_user_code_active=0;return g_user_output_seen;}
const char *kix_tcc_output(void){return g_output;}
void kix_tcc_output_text(const char *s){if(!s)return;while(*s)out_char(*s++);}
void kix_tcc_output_line(const char *s){kix_tcc_output_text(s);out_char('\n');}

void kix_tcc_runtime_init(const KixProgramAPI *api){
    g_api=api;
    for(unsigned int i=0;i<TCC_ARENA_COUNT;++i){
        g_arenas[i]=(unsigned char*)api->alloc(TCC_ARENA_BYTES);
        g_first_blocks[i]=0;
        if(g_arenas[i]){
            g_first_blocks[i]=(HeapBlock*)g_arenas[i];
            g_first_blocks[i]->size=TCC_ARENA_BYTES-(unsigned int)sizeof(HeapBlock);
            g_first_blocks[i]->free=1u;
            g_first_blocks[i]->next=0;
        }
    }
    for(unsigned int i=0;i<TCC_FD_COUNT;++i)g_fds[i].used=0;
    g_user_exit_active=0;
    g_user_exit_code=0;
    g_user_code_active=0;
    g_user_output_seen=0;
    kix_tcc_output_clear();
}

void *malloc(size_t requested){
    if(requested>0xFFFFFFFFu)return 0;
    unsigned int n=align8((unsigned int)requested);
    if(!n)n=8u;
    for(unsigned int arena=0;arena<TCC_ARENA_COUNT;++arena){
        for(HeapBlock *b=g_first_blocks[arena];b;b=b->next){
            if(!b->free||b->size<n)continue;
            if(b->size>=n+(unsigned int)sizeof(HeapBlock)+16u){
                HeapBlock *split=(HeapBlock*)((unsigned char*)(b+1)+n);
                split->size=b->size-n-(unsigned int)sizeof(HeapBlock);
                split->free=1u;split->next=b->next;
                b->next=split;b->size=n;
            }
            b->free=0u;
            return b+1;
        }
    }
    return 0;
}
void free(void *ptr){
    if(!ptr)return;
    HeapBlock *b=((HeapBlock*)ptr)-1;
    for(unsigned int arena=0;arena<TCC_ARENA_COUNT;++arena){
        if(!g_arenas[arena]||(unsigned char*)b<g_arenas[arena]||
           (unsigned char*)b>=g_arenas[arena]+TCC_ARENA_BYTES)continue;
        b->free=1u;
        for(HeapBlock *p=g_first_blocks[arena];p&&p->next;){
            if(p->free&&p->next->free){
                p->size+=(unsigned int)sizeof(HeapBlock)+p->next->size;
                p->next=p->next->next;
            }else p=p->next;
        }
        return;
    }
}
void *realloc(void *ptr,size_t requested){
    if(!ptr)return malloc(requested);
    if(!requested){free(ptr);return 0;}
    HeapBlock *b=((HeapBlock*)ptr)-1;
    unsigned int n=align8((unsigned int)requested);
    if(!n)n=8u;
    if(b->size>=n)return ptr;
    if(b->next&&b->next->free&&b->size+(unsigned int)sizeof(HeapBlock)+b->next->size>=n){
        b->size+=(unsigned int)sizeof(HeapBlock)+b->next->size;
        b->next=b->next->next;
        if(b->size>=n+(unsigned int)sizeof(HeapBlock)+16u){
            HeapBlock *split=(HeapBlock*)((unsigned char*)(b+1)+n);
            split->size=b->size-n-(unsigned int)sizeof(HeapBlock);
            split->free=1u;split->next=b->next;b->next=split;b->size=n;
        }
        return ptr;
    }
    void *next=malloc(requested);
    if(!next)return 0;
    unsigned int copy=b->size<n?b->size:n;
    memcpy(next,ptr,copy);free(ptr);return next;
}

void *memcpy(void *dst,const void *src,size_t n){
    unsigned char *d=(unsigned char*)dst;const unsigned char *p=(const unsigned char*)src;
    for(size_t i=0;i<n;++i)d[i]=p[i];return dst;
}
void *memmove(void *dst,const void *src,size_t n){
    unsigned char *d=(unsigned char*)dst;const unsigned char *p=(const unsigned char*)src;
    if(d<p){for(size_t i=0;i<n;++i)d[i]=p[i];}
    else if(d>p){while(n){--n;d[n]=p[n];}}
    return dst;
}
void *memset(void *dst,int value,size_t n){
    unsigned char *d=(unsigned char*)dst;for(size_t i=0;i<n;++i)d[i]=(unsigned char)value;return dst;
}
int memcmp(const void *a,const void *b,size_t n){
    const unsigned char *x=(const unsigned char*)a,*y=(const unsigned char*)b;
    for(size_t i=0;i<n;++i)if(x[i]!=y[i])return (int)x[i]-(int)y[i];return 0;
}
size_t strlen(const char *s){size_t n=0;if(s)while(s[n])++n;return n;}
int strcmp(const char *a,const char *b){
    while(*a&&*a==*b){++a;++b;}return (unsigned char)*a-(unsigned char)*b;
}
int strncmp(const char *a,const char *b,size_t n){
    for(size_t i=0;i<n;++i){unsigned char x=(unsigned char)a[i],y=(unsigned char)b[i];if(x!=y)return (int)x-(int)y;if(!x)return 0;}return 0;
}
char *strcpy(char *dst,const char *src){char *out=dst;while((*dst++=*src++)!=0){}return out;}
char *strncpy(char *dst,const char *src,size_t n){
    char *out=dst;size_t i=0;for(;i<n&&src[i];++i)dst[i]=src[i];for(;i<n;++i)dst[i]=0;return out;
}
char *strcat(char *dst,const char *src){strcpy(dst+strlen(dst),src);return dst;}
char *strncat(char *dst,const char *src,size_t n){
    size_t i=strlen(dst),j=0;while(j<n&&src[j])dst[i++]=src[j++];dst[i]=0;return dst;
}
char *strchr(const char *s,int c){
    for(;;++s){if((unsigned char)*s==(unsigned char)c)return (char*)s;if(!*s)return 0;}
}
char *strrchr(const char *s,int c){
    const char *found=0;for(;;++s){if((unsigned char)*s==(unsigned char)c)found=s;if(!*s)break;}return (char*)found;
}
char *strstr(const char *haystack,const char *needle){
    if(!*needle)return (char*)haystack;
    for(;*haystack;++haystack){size_t i=0;while(needle[i]&&haystack[i]&&needle[i]==haystack[i])++i;if(!needle[i])return (char*)haystack;}
    return 0;
}

void *memchr(const void *ptr,int value,size_t count){
    const unsigned char *p=(const unsigned char*)ptr;
    for(size_t i=0;i<count;++i)if(p[i]==(unsigned char)value)return (void*)(p+i);
    return 0;
}
char *strdup(const char *s){
    if(!s)return 0;size_t n=strlen(s)+1u;char *p=(char*)malloc(n);
    if(p)memcpy(p,s,n);return p;
}
char *strpbrk(const char *s,const char *accept){
    for(;*s;++s)for(const char *a=accept;*a;++a)if(*s==*a)return (char*)s;
    return 0;
}
size_t strspn(const char *s,const char *accept){
    size_t n=0;while(s[n]){int found=0;for(const char *a=accept;*a;++a)if(s[n]==*a){found=1;break;}if(!found)break;++n;}return n;
}
size_t strcspn(const char *s,const char *reject){
    size_t n=0;while(s[n]){int found=0;for(const char *a=reject;*a;++a)if(s[n]==*a){found=1;break;}if(found)break;++n;}return n;
}
int strcasecmp(const char *a,const char *b){
    while(*a&&*b){char x=tolower((unsigned char)*a++),y=tolower((unsigned char)*b++);if(x!=y)return x-y;}return (unsigned char)*a-(unsigned char)*b;
}
int strncasecmp(const char *a,const char *b,size_t n){
    while(n&&*a&&*b){char x=tolower((unsigned char)*a++),y=tolower((unsigned char)*b++);if(x!=y)return x-y;--n;}return n?((unsigned char)*a-(unsigned char)*b):0;
}
static char *strtok_cursor;
char *strtok(char *s,const char *delim){
    if(s)strtok_cursor=s;else if(!strtok_cursor)return 0;
    while(*strtok_cursor&&strpbrk((char[]){*strtok_cursor,0},delim))++strtok_cursor;
    if(!*strtok_cursor)return 0;char *start=strtok_cursor;
    while(*strtok_cursor&&!strpbrk((char[]){*strtok_cursor,0},delim))++strtok_cursor;
    if(*strtok_cursor)*strtok_cursor++=0;else strtok_cursor=0;
    return start;
}
void *calloc(size_t count,size_t size){
    if(size&&count>0xFFFFFFFFu/size)return 0;
    size_t n=count*size;void *p=malloc(n);if(p)memset(p,0,n);return p;
}
void *kix_tcc_realloc(void *ptr,unsigned long size){
    if(size>0xFFFFFFFFu)return 0;
    if(!size){free(ptr);return 0;}
    return realloc(ptr,(size_t)size);
}
void *kix_tcc_malloc(size_t size){return malloc(size);}
void kix_tcc_free(void *ptr){free(ptr);}

static int find_fd(void){
    for(int i=0;i<TCC_FD_COUNT;++i)if(!g_fds[i].used)return i;
    errno=EMFILE;return -1;
}
static const char *root_name(const char *path,char *out,unsigned int capacity){
    if(!path||!out||capacity<3u)return 0;
    while(*path=='/'||*path=='\\')++path;
    if(!*path)return 0;
    unsigned int n=1u,component=0u;
    out[0]='/';
    while(*path){
        char c=*path++;
        if(c=='\\')c='/';
        if(c=='/'){
            if(!component||component>12u||out[n-1u]=='/')return 0;
            if((component==1u&&out[n-1u]=='.')||
               (component==2u&&out[n-2u]=='.'&&out[n-1u]=='.'))return 0;
            if(n+1u>=capacity)return 0;
            out[n++]='/';component=0u;continue;
        }
        if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||
             (c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'))return 0;
        if(n+1u>=capacity||component>=12u)return 0;
        out[n++]=c;++component;
    }
    if(!component||component>12u||out[n-1u]=='/')return 0;
    if((component==1u&&out[n-1u]=='.')||
       (component==2u&&out[n-2u]=='.'&&out[n-1u]=='.'))return 0;
    out[n]=0;
    return out;
}
int open(const char *path,int flags,...){
    if((flags&O_WRONLY)||(flags&O_RDWR)){errno=EROFS;return -1;}
    char name[64];
    if(!root_name(path,name,sizeof(name))){errno=ENOENT;return -1;}
    int slot=find_fd();if(slot<0)return -1;
    unsigned char *data=(unsigned char*)malloc(TCC_FILE_CAP);
    if(!data){errno=ENOMEM;return -1;}
    unsigned int n=0;
    if(!g_api||!g_api->file_read||g_api->file_read(name,data,TCC_FILE_CAP,&n)!=0){
        free(data);errno=ENOENT;return -1;
    }
    g_fds[slot].used=1u;g_fds[slot].size=n;g_fds[slot].position=0;g_fds[slot].data=data;
    return TCC_FD_FIRST+slot;
}
ssize_t read(int fd,void *buffer,size_t count){
    int slot=fd-TCC_FD_FIRST;
    if(slot<0||slot>=TCC_FD_COUNT||!g_fds[slot].used){errno=EBADF;return -1;}
    KixFileDesc *f=&g_fds[slot];
    unsigned int remain=f->size-f->position;
    unsigned int n=(unsigned int)count<remain?(unsigned int)count:remain;
    if(n)memcpy(buffer,f->data+f->position,n);
    f->position+=n;return (ssize_t)n;
}
ssize_t write(int fd,const void *buffer,size_t count){
    if(fd==1||fd==2){const char *p=(const char*)buffer;for(size_t i=0;i<count;++i)out_char(p[i]);return (ssize_t)count;}
    errno=EBADF;return -1;
}
int close(int fd){
    int slot=fd-TCC_FD_FIRST;
    if(slot<0||slot>=TCC_FD_COUNT||!g_fds[slot].used){errno=EBADF;return -1;}
    free(g_fds[slot].data);g_fds[slot].data=0;g_fds[slot].used=0;return 0;
}
off_t lseek(int fd,off_t offset,int origin){
    int slot=fd-TCC_FD_FIRST;
    if(slot<0||slot>=TCC_FD_COUNT||!g_fds[slot].used){errno=EBADF;return -1;}
    KixFileDesc *f=&g_fds[slot];int next;
    if(origin==SEEK_SET)next=offset;
    else if(origin==SEEK_CUR)next=(int)f->position+offset;
    else if(origin==SEEK_END)next=(int)f->size+offset;
    else{errno=EINVAL;return -1;}
    if(next<0||next>(int)f->size){errno=EINVAL;return -1;}
    f->position=(unsigned int)next;return next;
}
int access(const char *path,int mode){(void)mode;int fd=open(path,O_RDONLY);if(fd<0)return -1;close(fd);return 0;}
int stat(const char *path,struct stat *st){
    if(!st){errno=EINVAL;return -1;}
    int fd=open(path,O_RDONLY);if(fd<0)return -1;
    int n=(int)g_fds[fd-TCC_FD_FIRST].size;close(fd);
    memset(st,0,sizeof(*st));st->st_mode=S_IFREG|0444;st->st_size=n;return 0;
}
int fstat(int fd,struct stat *st){
    int slot=fd-TCC_FD_FIRST;
    if(slot<0||slot>=TCC_FD_COUNT||!g_fds[slot].used||!st){errno=EBADF;return -1;}
    memset(st,0,sizeof(*st));st->st_mode=S_IFREG|0444;st->st_size=g_fds[slot].size;return 0;
}
int unlink(const char *path){(void)path;errno=EROFS;return -1;}
int chdir(const char *path){return (!path||!path[0]||path[0]=='/')?0:-1;}
char *getcwd(char *buffer,size_t size){if(!buffer||size<2u){errno=EINVAL;return 0;}buffer[0]='/';buffer[1]=0;return buffer;}
char *realpath(const char *path,char *resolved){
    char tmp[64];if(!root_name(path,tmp,sizeof(tmp))){errno=ENOENT;return 0;}
    unsigned int n=(unsigned int)strlen(tmp);
    char *out=resolved?resolved:(char*)malloc(n+1u);if(!out)return 0;
    memcpy(out,tmp,n+1u);return out;
}
int getpid(void){return g_api&&g_api->get_pid?(int)g_api->get_pid():1;}
int isatty(int fd){return fd==0||fd==1||fd==2;}
char *getenv(const char *name){(void)name;return 0;}
int mprotect(void *address,size_t length,int protection){(void)address;(void)length;(void)protection;return 0;}

static struct KixFILE file_pool[8];
FILE *fopen(const char *path,const char *mode){
    if(!mode||mode[0]!='r'){errno=EROFS;return 0;}
    int fd=open(path,O_RDONLY);if(fd<0)return 0;
    for(unsigned int i=0;i<8u;++i)if(!file_pool[i].standard&&file_pool[i].fd==0){file_pool[i].fd=fd;return (FILE*)&file_pool[i];}
    close(fd);errno=EMFILE;return 0;
}
int fclose(FILE *stream){
    if(!stream)return EOF;struct KixFILE *f=(struct KixFILE*)stream;
    if(f->standard)return 0;int fd=f->fd;f->fd=0;return close(fd);
}
size_t fread(void *ptr,size_t size,size_t count,FILE *stream){
    if(!stream||!size||!count)return 0;struct KixFILE *f=(struct KixFILE*)stream;
    if(f->standard)return 0;ssize_t n=read(f->fd,ptr,size*count);return n<0?0u:(size_t)n/size;
}
size_t fwrite(const void *ptr,size_t size,size_t count,FILE *stream){
    if(!stream||!size||!count)return 0;struct KixFILE *f=(struct KixFILE*)stream;
    if(f->standard==1&&f->fd==0)return 0;
    if(f->standard||f->fd==1||f->fd==2){const char *p=(const char*)ptr;size_t n=size*count;for(size_t i=0;i<n;++i)out_char(p[i]);return count;}
    return 0;
}
int fseek(FILE *stream,long offset,int origin){if(!stream)return -1;struct KixFILE *f=(struct KixFILE*)stream;return f->standard?-1:(int)lseek(f->fd,(off_t)offset,origin);}
long ftell(FILE *stream){if(!stream)return -1;struct KixFILE *f=(struct KixFILE*)stream;return f->standard?0:(long)lseek(f->fd,0,SEEK_CUR);}
int feof(FILE *stream){if(!stream)return 1;struct KixFILE *f=(struct KixFILE*)stream;int slot=f->fd-TCC_FD_FIRST;return f->standard||slot<0||slot>=TCC_FD_COUNT||g_fds[slot].position>=g_fds[slot].size;}
int ferror(FILE *stream){(void)stream;return 0;}
int fileno(FILE *stream){if(!stream)return -1;return ((struct KixFILE*)stream)->fd;}
int fflush(FILE *stream){(void)stream;return 0;}
char *fgets(char *s,int n,FILE *stream){
    if(!s||n<=0||!stream)return 0;int i=0,c;
    while(i+1<n&&(c=(int)fgetc(stream))!=EOF){s[i++]=(char)c;if(c=='\n')break;}
    if(!i)return 0;s[i]=0;return s;
}
int fgetc(FILE *stream){unsigned char c;return fread(&c,1,1,stream)==1?c:EOF;}
int getchar(void){return EOF;}
int gettimeofday(struct timeval *tv,void *zone){
    (void)zone;if(!tv)return -1;unsigned int ticks=g_api&&g_api->get_ticks?g_api->get_ticks():0;
    tv->tv_sec=ticks/100u;tv->tv_usec=(long)(ticks%100u)*10000L;return 0;
}
time_t time(time_t *out){struct timeval tv;gettimeofday(&tv,0);if(out)*out=tv.tv_sec;return tv.tv_sec;}
struct tm *localtime(const time_t *value){static struct tm t;(void)value;memset(&t,0,sizeof(t));return &t;}
struct tm *gmtime(const time_t *value){return localtime(value);}
char *ctime(const time_t *value){(void)value;return "KIX time\n";}
double difftime(time_t a,time_t b){(void)a;(void)b;return 0.0;}

int abs(int x){return x<0?-x:x;}
long labs(long x){return x<0?-x:x;}
int rand(void){g_rand_seed=g_rand_seed*1103515245u+12345u;return (int)((g_rand_seed>>16)&32767u);}
void srand(unsigned int seed){g_rand_seed=seed;}
char *strerror(int e){
    switch(e){case ENOENT:return "file not found";case ENOMEM:return "out of memory";case EINVAL:return "invalid argument";case EROFS:return "read only";case EBADF:return "bad file";default:return "KIX I/O error";}
}
void perror(const char *s){if(s&&*s){fprintf(stderr,"%s: ",s);}fprintf(stderr,"%s\n",strerror(errno));}

int atoi(const char *s){return (int)strtol(s,0,10);}
long atol(const char *s){return strtol(s,0,10);}
static int digit_value(int c){
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='z')return c-'a'+10;
    if(c>='A'&&c<='Z')return c-'A'+10;
    return -1;
}
long long strtoll(const char *s,char **end,int base){
    const char *p=s;while(*p==' '||*p=='\t'||*p=='\n')++p;int sign=1;if(*p=='-'||*p=='+'){if(*p++=='-')sign=-1;}
    if(base==0){if(p[0]=='0'&&(p[1]=='x'||p[1]=='X'))base=16,p+=2;else if(p[0]=='0')base=8;else base=10;}
    else if(base==16&&p[0]=='0'&&(p[1]=='x'||p[1]=='X'))p+=2;
    unsigned long long v=0;int d,any=0;while((d=digit_value(*p))>=0&&d<base){v=v*(unsigned int)base+(unsigned int)d;++p;any=1;}
    if(end)*end=(char*)(any?p:s);return (long long)(sign<0?-(long long)v:(long long)v);
}
unsigned long long strtoull(const char *s,char **end,int base){return (unsigned long long)strtoll(s,end,base);}
long strtol(const char *s,char **end,int base){return (long)strtoll(s,end,base);}
unsigned long strtoul(const char *s,char **end,int base){return (unsigned long)strtoull(s,end,base);}
double strtod(const char *s,char **end){if(end)*end=(char*)s;return 0.0;}
float strtof(const char *s,char **end){if(end)*end=(char*)s;return 0.0f;}
long double strtold(const char *s,char **end){if(end)*end=(char*)s;return 0.0L;}
void qsort(void *base,size_t count,size_t width,int(*cmp)(const void*,const void*)){
    if(!base||!cmp||!width)return;unsigned char *p=(unsigned char*)base;
    for(size_t i=1;i<count;++i){size_t j=i;while(j&&cmp(p+(j-1u)*width,p+j*width)>0){
        for(size_t k=0;k<width;++k){unsigned char t=p[(j-1u)*width+k];p[(j-1u)*width+k]=p[j*width+k];p[j*width+k]=t;}--j;
    }}
}
int isalpha(int c){return(c>='a'&&c<='z')||(c>='A'&&c<='Z');}
int isalnum(int c){return isalpha(c)||isdigit(c);}
int isdigit(int c){return c>='0'&&c<='9';}
int isspace(int c){return c==' '||c=='\t'||c=='\n'||c=='\r'||c=='\f'||c=='\v';}
int isupper(int c){return c>='A'&&c<='Z';}
int islower(int c){return c>='a'&&c<='z';}
int isprint(int c){return c>=32&&c<127;}
int isgraph(int c){return c>32&&c<127;}
int ispunct(int c){return isgraph(c)&&!isalnum(c);}
int iscntrl(int c){return c<32||c==127;}
int isxdigit(int c){return isdigit(c)||(c>='a'&&c<='f')||(c>='A'&&c<='F');}
int toupper(int c){return islower(c)?c-32:c;}
int tolower(int c){return isupper(c)?c+32:c;}

double fabs(double x){return x;}
double floor(double x){(void)x;return 0.0;}
double ceil(double x){(void)x;return 0.0;}
double trunc(double x){(void)x;return 0.0;}
double round(double x){(void)x;return 0.0;}
double sqrt(double x){(void)x;return 0.0;}
double pow(double x,double y){(void)x;(void)y;return 0.0;}
double fmod(double x,double y){(void)x;(void)y;return 0.0;}
double frexp(double x,int *e){(void)x;if(e)*e=0;return 0.0;}
double ldexp(double x,int e){
    if(x==0.0)return x;
    if(e>1020){while(e>0){x*=2.0;--e;}return x;}
    if(e<-1020){while(e<0){x*=0.5;++e;}return x;}
    while(e>=16){x*=65536.0;e-=16;}
    while(e<=-16){x/=65536.0;e+=16;}
    while(e>0){x*=2.0;--e;}
    while(e<0){x*=0.5;++e;}
    return x;
}
long double ldexpl(long double x,int e){return (long double)ldexp((double)x,e);}
double modf(double x,double *ip){(void)x;if(ip)*ip=0.0;return 0.0;}

static void put_padded(char *dst,unsigned int cap,unsigned int *pos,const char *s,unsigned int len,int width,char pad,int left){
    while(!left&&width>(int)len){if(*pos+1u<cap)dst[*pos]=pad;++*pos;--width;}
    for(unsigned int i=0;i<len;++i){if(*pos+1u<cap)dst[*pos]=s[i];++*pos;}
    while(left&&width>(int)len){if(*pos+1u<cap)dst[*pos]=' ';++*pos;--width;}
}
static int number_string(char *buf,unsigned long long v,unsigned int base,int upper){
    const char *digits=upper?"0123456789ABCDEF":"0123456789abcdef";char tmp[32];int n=0;
    do{tmp[n++]=digits[v%base];v/=base;}while(v&&n<31);
    for(int i=0;i<n;++i)buf[i]=tmp[n-1-i];buf[n]=0;return n;
}
int vsnprintf(char *dst,size_t cap,const char *fmt,va_list args){
    unsigned int pos=0;
    for(const char *p=fmt;*p;++p){
        if(*p!='%'){if(pos+1u<cap)dst[pos]=*p;++pos;continue;}
        ++p;if(*p=='%'){if(pos+1u<cap)dst[pos]='%';++pos;continue;}
        int left=0,zero=0,plus=0,alternate=0;
        while(*p=='-'||*p=='0'||*p=='+'||*p=='#'||*p==' '){
            if(*p=='-')left=1;if(*p=='0')zero=1;if(*p=='+')plus=1;if(*p=='#')alternate=1;++p;
        }
        int width=0;while(*p>='0'&&*p<='9'){width=width*10+(*p++-'0');if(width>1000)width=1000;}
        int precision=-1;if(*p=='.'){precision=0;++p;while(*p>='0'&&*p<='9'){precision=precision*10+(*p++-'0');if(precision>1000)precision=1000;}}
        int length=0;if(*p=='l'){length=1;++p;if(*p=='l'){length=2;++p;}}else if(*p=='z'){length=3;++p;}else if(*p=='h'){length=4;++p;if(*p=='h')++p;}
        char tmp[96];int n=0;char sign=0;unsigned long long v=0;unsigned int base=10;int uns=0;
        switch(*p){
        case 's':{const char *s=va_arg(args,const char*);if(!s)s="(null)";n=(int)strlen(s);if(precision>=0&&n>precision)n=precision;put_padded(dst,(unsigned int)cap,&pos,s,(unsigned int)n,width,' ',left);break;}
        case 'c':tmp[0]=(char)va_arg(args,int);n=1;put_padded(dst,(unsigned int)cap,&pos,tmp,1u,width,' ',left);break;
        case 'p':v=(unsigned int)(uintptr_t)va_arg(args,void*);base=16;alternate=1;zero=1; if(width<10)width=10; goto fmt_num;
        case 'd':case 'i':
            if(length==2)v=(unsigned long long)va_arg(args,long long);
            else if(length==1)v=(unsigned long long)va_arg(args,long);
            else v=(unsigned long long)va_arg(args,int);
            if((long long)v<0){sign='-';v=(unsigned long long)(-(long long)v);}else if(plus)sign='+';base=10;goto fmt_num;
        case 'u':uns=1;v=length==2?va_arg(args,unsigned long long):(length==1?va_arg(args,unsigned long):(unsigned int)va_arg(args,unsigned int));base=10;goto fmt_num;
        case 'x':case 'X':uns=1;v=length==2?va_arg(args,unsigned long long):(length==1?va_arg(args,unsigned long):(unsigned int)va_arg(args,unsigned int));base=16;goto fmt_num;
        case 'o':uns=1;v=length==2?va_arg(args,unsigned long long):(length==1?va_arg(args,unsigned long):(unsigned int)va_arg(args,unsigned int));base=8;goto fmt_num;
        case 'f':case 'g':case 'e':{
            (void)va_arg(args,double);
            const char *unsupported="[float]";
            n=(int)strlen(unsupported);
            put_padded(dst,(unsigned int)cap,&pos,unsupported,(unsigned int)n,width,' ',left);
            break;
        }
        case 'n':{int *out=va_arg(args,int*);if(out)*out=(int)pos;break;}
        default:if(pos+1u<cap)dst[pos]=*p;++pos;break;
        }
        continue;
fmt_num:
        n=number_string(tmp,v,base,*p=='X');
        if(precision==0&&v==0)n=0;
        if(precision>n){int add=precision-n;memmove(tmp+add,tmp,n);memset(tmp,'0',add);n=precision;}
        if(alternate&&base==16){memmove(tmp+2,tmp,n);tmp[0]='0';tmp[1]=(*p=='X')?'X':'x';n+=2;}
        else if(alternate&&base==8&&(!n||tmp[0]!='0')){memmove(tmp+1,tmp,n);tmp[0]='0';++n;}
        if(sign){memmove(tmp+1,tmp,n);tmp[0]=sign;++n;}
        put_padded(dst,(unsigned int)cap,&pos,tmp,(unsigned int)n,width,zero&&!left?'0':' ',left);
        continue;
fmt_text:
        if(sign){memmove(tmp+1,tmp,n);tmp[0]=sign;++n;}
        put_padded(dst,(unsigned int)cap,&pos,tmp,(unsigned int)n,width,' ',left);
    }
    if(cap){dst[pos<cap?pos:(unsigned int)cap-1u]=0;}
    return (int)pos;
}
int snprintf(char *dst,size_t cap,const char *fmt,...){va_list ap;va_start(ap,fmt);int n=vsnprintf(dst,cap,fmt,ap);va_end(ap);return n;}
int sprintf(char *dst,const char *fmt,...){va_list ap;va_start(ap,fmt);int n=vsnprintf(dst,0xFFFFFFFFu,fmt,ap);va_end(ap);return n;}
static int emit_printf(const char *fmt,va_list ap){char tmp[1024];int n=vsnprintf(tmp,sizeof(tmp),fmt,ap);if(n<0)return n;for(int i=0;i<n&&tmp[i];++i)out_char(tmp[i]);return n;}
int printf(const char *fmt,...){va_list ap;va_start(ap,fmt);int n=emit_printf(fmt,ap);va_end(ap);return n;}
int vprintf(const char *fmt,va_list ap){return emit_printf(fmt,ap);}
int fprintf(FILE *stream,const char *fmt,...){va_list ap;va_start(ap,fmt);int n=emit_printf(fmt,ap);va_end(ap);(void)stream;return n;}
int vfprintf(FILE *stream,const char *fmt,va_list ap){(void)stream;return emit_printf(fmt,ap);}
int puts(const char *s){kix_tcc_output_text(s);out_char('\n');return 0;}
int putchar(int c){out_char((char)c);return c;}
int fputs(const char *s,FILE *stream){(void)stream;kix_tcc_output_text(s);return 0;}

void exit(int code){g_user_exit_code=code;if(g_user_exit_active)longjmp(g_user_exit_env,1);}
void abort(void){exit(134);}
void __kix_assert_fail(const char *expr,const char *file,unsigned int line){fprintf(stderr,"assertion failed: %s (%s:%u)\n",expr,file,line);exit(134);}
