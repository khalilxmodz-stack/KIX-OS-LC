#ifndef _KIX_UNISTD_H
#define _KIX_UNISTD_H
#include <sys/types.h>
extern char **environ;
ssize_t read(int,void *,size_t);
ssize_t write(int,const void *,size_t);
int close(int);
off_t lseek(int,off_t,int);
int unlink(const char *);
int access(const char *,int);
char *getcwd(char *,size_t);
int chdir(const char *);
int isatty(int);
int getpid(void);
#endif
