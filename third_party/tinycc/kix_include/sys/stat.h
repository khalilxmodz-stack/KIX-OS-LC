#ifndef _KIX_SYS_STAT_H
#define _KIX_SYS_STAT_H
#include <sys/types.h>
struct stat {
    off_t st_size;
    mode_t st_mode;
    time_t st_mtime;
    unsigned int st_ino,st_nlink,st_uid,st_gid;
    unsigned int st_blksize,st_blocks;
};
#define S_IFMT 0170000
#define S_IFREG 0100000
#define S_IFDIR 0040000
#define S_ISREG(m) (((m)&S_IFMT)==S_IFREG)
#define S_ISDIR(m) (((m)&S_IFMT)==S_IFDIR)
int stat(const char *,struct stat *);
int fstat(int,struct stat *);
#endif
