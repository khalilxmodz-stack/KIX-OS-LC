#ifndef _KIX_ERRNO_H
#define _KIX_ERRNO_H
extern int errno;
#define EPERM 1
#define EINTR 4
#define EMFILE 24
#define EROFS 30
#define ENOTDIR 20
#define EISDIR 21
#define ESPIPE 29
#define EOVERFLOW 75
#define EPIPE 32
#define ENOENT 2
#define EIO 5
#define EBADF 9
#define ENOMEM 12
#define EACCES 13
#define EEXIST 17
#define EINVAL 22
#define ENOSPC 28
#define ERANGE 34
#define ENOSYS 38
#define ENOTSUP 95
char *strerror(int);
#endif
